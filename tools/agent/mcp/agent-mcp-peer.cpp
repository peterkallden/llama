#include "agent-mcp-peer.h"
#include "../tooling/agent-tool-provider.h"
#include "common/base64.hpp"
#include "agent/interaction.h"
#include "hash/hash.h"
#include <algorithm>
#include <thread>

using json = nlohmann::ordered_json;
json agent_mcp_client_metadata() {
    return {{"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
        {"io.modelcontextprotocol/clientInfo", {{"name", "llama-agent"}, {"version", "0.2"}}},
        {"io.modelcontextprotocol/clientCapabilities", {{"extensions", {
            {"io.modelcontextprotocol/ui", {{"mimeTypes", json::array({"text/html;profile=mcp-app"})}}},
            {"io.modelcontextprotocol/skills", json::object()}, {"io.modelcontextprotocol/tasks", json::object()}}}}}};
}
json agent_mcp_modern_params(const json & params) {
    auto out = params;
    auto metadata = agent_mcp_client_metadata();
    if (out.contains("_meta") && out["_meta"].is_object()) {
        const auto capabilities = out["_meta"].value("io.modelcontextprotocol/clientCapabilities", json::object());
        if (capabilities.is_object() && capabilities.contains("elicitation"))
            metadata["io.modelcontextprotocol/clientCapabilities"]["elicitation"] = capabilities["elicitation"];
    }
    out["_meta"] = std::move(metadata);
    return out;
}
std::string agent_mcp_encode_header_name(const std::string & name) {
    if ((!name.empty() && (name.front() == ' ' || name.back() == ' ' || name.front() == '\t' || name.back() == '\t')) ||
            name.rfind("=?base64?", 0) == 0 || std::any_of(name.begin(), name.end(), [](unsigned char ch) { return ch < 32 || ch > 126; }))
        return "=?base64?" + base64::encode(name) + "?=";
    return name;
}
bool agent_mcp_probe_peer(const agent_mcp_exchange & exchange, bool & modern, json & capabilities,
        std::string & error, agent_mcp_deadline deadline) try {
    json reply;
    if (!exchange("server/discover", json::object(), reply, error, deadline)) return false;
    if (reply.contains("result") && reply["result"].is_object() && reply["result"].value("resultType", "") == "complete") {
        const auto & result = reply["result"];
        if (!result.contains("supportedVersions") || !result["supportedVersions"].is_array() ||
                std::find(result["supportedVersions"].begin(), result["supportedVersions"].end(), "2026-07-28") == result["supportedVersions"].end() ||
                !result.contains("capabilities") || !result["capabilities"].is_object()) {
            error = "Modern MCP discovery has no supported version or valid capabilities"; return false;
        }
        modern = true; capabilities = result["capabilities"]; error.clear(); return true;
    }
    if (reply.contains("error") && reply["error"].is_object()) {
        const auto code = reply["error"].value("code", 0);
        if (code == -32020 || code == -32021 || code == -32022) {
            error = "Modern MCP peer rejected discovery; legacy downgrade is not allowed"; return false;
        }
        if (code == -32601) { modern = false; capabilities = json::object(); error.clear(); return true; }
    }
    error = "Invalid MCP discovery response"; return false;
}
catch (...) { error = "Invalid MCP discovery response"; return false; }
bool agent_mcp_complete_remote_call(const agent_mcp_exchange & exchange, const agent_tool_context & context,
        const json & initial, json & result, std::string & error, agent_mcp_deadline deadline) try {
    agent_mcp_response response;
    if (!agent_mcp_parse_response(initial, response, error)) return false;
    if (response.kind == agent_mcp_response_kind::complete) { result = response.value; return true; }
    if (response.kind == agent_mcp_response_kind::input_required) {
        error = "MCP operation requires host interaction"; return false;
    }
    const auto id = response.value.at("taskId").get<std::string>();
    auto state = response.value;
    for (size_t polls = 0; polls < 10000; ++polls) {
        if (context.execution_control.should_stop() || (deadline && std::chrono::steady_clock::now() >= *deadline)) {
            json ignored; std::string cleanup_error;
            exchange("tasks/cancel", {{"taskId", id}}, ignored, cleanup_error,
                std::chrono::steady_clock::now() + std::chrono::milliseconds(250));
            error = "Remote MCP task stop requested or deadline exceeded"; return false;
        }
        const auto status = state.value("status", "");
        if (status == "completed" && (state.contains("result") || polls != 0)) {
            if (!state.contains("result") || !state["result"].is_object()) { error = "Completed remote task has no result"; return false; }
            agent_mcp_response final;
            if (!agent_mcp_parse_response(state["result"], final, error) || final.kind != agent_mcp_response_kind::complete) {
                error = "Remote task returned a nonterminal final result"; return false;
            }
            result = final.value; return true;
        }
        if (status == "failed" || status == "cancelled") { error = "Remote MCP task terminated without a tool result"; return false; }
        if (status == "input_required") { error = "Remote MCP task requires host interaction"; return false; }
        if (status != "working" && status != "completed") { error = "Invalid remote MCP task status"; return false; }
        if (state.contains("pollIntervalMs") && !state["pollIntervalMs"].is_number_unsigned()) { error = "Invalid remote task polling interval"; return false; }
        const auto interval = std::clamp<uint64_t>(state.value("pollIntervalMs", uint64_t(250)), 10, 1000);
        const auto wake = std::chrono::steady_clock::now() + std::chrono::milliseconds(interval);
        while (std::chrono::steady_clock::now() < wake && !context.execution_control.should_stop() &&
                (!deadline || std::chrono::steady_clock::now() < *deadline)) std::this_thread::sleep_for(std::chrono::milliseconds(10));
        json reply;
        if (!exchange("tasks/get", {{"taskId", id}}, reply, error, deadline)) return false;
        if (!reply.contains("result") || !reply["result"].is_object()) { error = "Remote task status response is invalid"; return false; }
        state = reply["result"];
        if (state.value("taskId", "") != id) { error = "Remote task identity changed"; return false; }
    }
    error = "Remote task polling budget exceeded"; return false;
}

catch (...) { error = "Invalid remote MCP operation response"; return false; }

bool agent_mcp_host_protocol_method(const std::string & method) {
    return method == "server/discover" || method == "resources/list" || method == "resources/read" ||
        method == "skills/list" || method == "skills/get" || method == "tasks/get" || method == "tasks/update" || method == "tasks/cancel";
}

namespace {
struct remote_interaction_call { agent_mcp_exchange exchange; json params; std::string key; std::string pending_key; std::optional<json> terminal;
    json response_keys = json::object(); json answered_requests = json::object(); json remote_requests = json::object();
    bool has_request_state = false; };
}
bool agent_mcp_remote_call(const agent_mcp_exchange & transport, const agent_tool_context & context,
        const std::string & peer, const json & params, json & result, std::string & error, agent_mcp_deadline deadline) try {
    const nlohmann::json canonical = json::array({peer, context.request_id, context.turn_id, params,
        context.execution_control.interaction ? context.execution_control.interaction->operation() : ""});
    const auto identity = canonical.dump();
    const auto key = "mcp:" + hash_sha256_hex(identity.data(), identity.size());
    const auto interaction = context.execution_control.interaction;
    auto call = interaction ? std::static_pointer_cast<remote_interaction_call>(interaction->retained(key)) : nullptr;
    if (!call) {
        call = std::make_shared<remote_interaction_call>(); call->exchange = transport; call->params = params; call->key = key;
    }
    if (call->terminal) { result = *call->terminal; error.clear(); return true; }
    auto exchange = [&](const std::string & method, const json & arguments, json & out, std::string & failure, agent_mcp_deadline limit) {
        auto input = arguments;
        if (interaction) input["_meta"]["io.modelcontextprotocol/clientCapabilities"]["elicitation"]["form"] = json::object();
        if (!call->exchange(method, input, out, failure, limit)) return false;
        if (method == "tasks/get" && out.contains("result") && out["result"].is_object() &&
                out["result"].value("status", "") == "input_required" && out["result"].contains("inputRequests") &&
                out["result"]["inputRequests"].is_object()) {
            auto & requests = out["result"]["inputRequests"];
            for (const auto & answered : call->answered_requests.items())
                if (requests.contains(answered.key()) && requests[answered.key()] == answered.value()) requests.erase(answered.key());
            // Task updates are eventually consistent. An answered question is
            // observed until it changes, never presented or executed again.
            if (requests.empty()) out["result"]["status"] = "working";
        }
        return true;
    };
    const auto suspend = [&](const json & pending, const std::string & task_id, std::string & failure) {
        const auto bytes = pending.dump();
        const auto question_key = key + ":" + hash_sha256_hex(bytes.data(), bytes.size());
        if (interaction->responses(question_key)) { failure = "Remote peer repeated an already answered input request"; return false; }
        const auto requests = pending.value("inputRequests", json());
        if (!requests.is_object()) { failure = "Invalid remote input requests"; return false; }
        json projected = json::object(), response_keys = json::object();
        for (const auto & item : requests.items()) {
            const auto identity = question_key + ":" + item.key();
            const auto exposed = "input-" + hash_sha256_hex(identity.data(), identity.size());
            projected[exposed] = item.value(); response_keys[exposed] = item.key();
        }
        if (!interaction->require(question_key, projected, pending.value("requestState", ""), task_id, failure)) return false;
        call->response_keys = std::move(response_keys); call->remote_requests = requests;
        call->has_request_state = pending.contains("requestState");
        call->pending_key = question_key; interaction->retain(key, call); return true;
    };
    json reply;
    if (interaction && interaction->request(call->pending_key)) {
        const auto request = *interaction->request(call->pending_key); const auto responses = interaction->responses(call->pending_key);
        if (!responses) { error = "MCP operation is awaiting input"; return false; }
        json remote_responses = json::object();
        for (const auto & item : responses->items()) {
            if (!call->response_keys.contains(item.key())) { error = "Input response identity is unavailable"; return false; }
            remote_responses[call->response_keys[item.key()].get<std::string>()] = item.value();
        }
        if (request.remote_task_id.empty()) {
            auto retry = call->params;
            if (call->has_request_state) retry["requestState"] = request.request_state;
            retry["inputResponses"] = remote_responses;
            if (!exchange("tools/call", retry, reply, error, deadline)) return false;
        } else {
            if (!exchange("tasks/update", {{"taskId", request.remote_task_id}, {"inputResponses", remote_responses}}, reply, error, deadline)) return false;
            if (!reply.contains("result") || !reply["result"].is_object() || reply["result"].value("resultType", "complete") != "complete") {
                error = "Invalid remote Task input acknowledgement"; return false;
            }
            for (const auto & item : call->remote_requests.items()) call->answered_requests[item.key()] = item.value();
            if (!exchange("tasks/get", {{"taskId", request.remote_task_id}}, reply, error, deadline) || !reply.contains("result")) return false;
            reply["result"]["resultType"] = "task";
        }
    } else if (!exchange("tools/call", params, reply, error, deadline)) return false;
    if (!reply.contains("result") || !reply["result"].is_object()) { error = "MCP operation has no result"; return false; }
    auto value = reply["result"];
    // Observe remote Task input while following the same Task, never repeat its initial call.
    const auto observe = [&](const std::string & method, const json & arguments, json & out, std::string & failure, agent_mcp_deadline limit) {
        if (!exchange(method, arguments, out, failure, limit)) return false;
        if (interaction && method == "tasks/get" && out.contains("result") &&
                out["result"].value("status", "") == "input_required") {
            const auto & pending = out["result"];
            if (!suspend(pending, pending.value("taskId", ""), failure)) return false;
        }
        return true;
    };
    agent_mcp_response classified;
    if (!agent_mcp_parse_response(value, classified, error)) return false;
    if (classified.kind == agent_mcp_response_kind::input_required ||
            (classified.kind == agent_mcp_response_kind::task && value.value("status", "") == "input_required")) {
        if (!interaction) { error = "MCP operation requires host interaction"; return false; }
        if (!suspend(value, classified.kind == agent_mcp_response_kind::task ? value.value("taskId", "") : "", error)) return false;
        error = "MCP operation is awaiting input"; return false;
    }
    if (!agent_mcp_complete_remote_call(observe, context, value, result, error, deadline)) return false;
    call->terminal = result;
    return true;
} catch (...) { error = "Invalid MCP interaction response"; return false; }
