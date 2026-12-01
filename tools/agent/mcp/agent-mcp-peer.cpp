#include "agent-mcp-peer.h"
#include "../tooling/agent-tool-provider.h"
#include "common/base64.hpp"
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
    out["_meta"] = agent_mcp_client_metadata();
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
