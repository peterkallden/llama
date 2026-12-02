#include "tools/agent/mcp/agent-mcp-peer.h"
#include "tools/agent/tooling/agent-tool-provider.h"
#include <stdexcept>
#include "agent/interaction.h"
#include <iostream>

using json = nlohmann::ordered_json;
static void check(bool valid, const char * message) { if (!valid) throw std::runtime_error(message); }
int main() {
    std::string error; bool modern = true; json capabilities;
    auto discover = [](const std::string & method, const json &, json & out, std::string &, agent_mcp_deadline) {
        check(method == "server/discover", "probe executed a non-discovery request");
        out = {{"result", {{"resultType", "complete"}, {"supportedVersions", json::array({"2026-07-28"})}, {"capabilities", {{"tools", json::object()}}}}}};
        return true;
    };
    check(agent_mcp_probe_peer(discover, modern, capabilities, error, {}) && modern, "modern peer not detected");
    check(agent_mcp_probe_peer([](const auto &, const auto &, json & out, auto &, auto) {
        out = {{"error", {{"code", -32601}}}}; return true;
    }, modern, capabilities, error, {}) && !modern, "legacy fallback failed");
    check(!agent_mcp_probe_peer([](const auto &, const auto &, json & out, auto &, auto) {
        out = {{"error", {{"code", -32022}}}}; return true;
    }, modern, capabilities, error, {}), "modern error caused a legacy downgrade");
    check(agent_mcp_encode_header_name("plain") == "plain" && agent_mcp_encode_header_name(" space").rfind("=?base64?", 0) == 0, "header encoding failed");
    int gets = 0, cancels = 0;
    const agent_mcp_exchange exchange = [&](const std::string & method, const json & params, json & out, std::string &, agent_mcp_deadline) {
        check(params["taskId"] == "fixture", "task identity not preserved");
        if (method == "tasks/cancel") { ++cancels; out = {{"result", {{"resultType", "complete"}}}}; return true; }
        check(method == "tasks/get", "remote tool was replayed"); ++gets;
        out = {{"result", {{"resultType", "complete"}, {"taskId", "fixture"}, {"status", "completed"},
            {"result", {{"isError", true}, {"content", json::array()}}}}}}; return true;
    };
    agent_tool_context context; json result;
    const json initial = {{"resultType", "task"}, {"taskId", "fixture"}, {"status", "working"}, {"pollIntervalMs", uint64_t(10)}};
    check(agent_mcp_complete_remote_call(exchange, context, initial, result, error, std::chrono::steady_clock::now() + std::chrono::seconds(1)), "task completion failed");
    check(gets == 1 && result["isError"] == true, "terminal tool error was changed");
    check(!agent_mcp_complete_remote_call(exchange, context, initial, result, error, std::chrono::steady_clock::now() - std::chrono::seconds(1)), "expired task was accepted");
    check(cancels == 1 && gets == 1, "cancellation was not propagated or task was polled after timeout");
    check(!agent_mcp_complete_remote_call(exchange, context, {{"resultType", "input_required"}, {"requestState", "opaque"}}, result, error, {}), "unhandled interaction was a success");
    context.execution_control.interaction = std::make_shared<common_agent_interaction_state>();
    context.execution_control.interaction->bind_operation("plan:step");
    int starts = 0, retries = 0; json original;
    const agent_mcp_exchange ask = [&](const auto & method, const json & params, json & out, auto &, auto) {
        check(method == "tools/call", "MRTR changed original method");
        if (!params.contains("requestState")) {
            ++starts; original = params;
            out = {{"result", {{"resultType", "input_required"}, {"requestState", "opaque"},
                {"inputRequests", {{"question", {{"method", "elicitation/create"}, {"params", {{"message", "Choose"},
                    {"requestedSchema", {{"type", "object"}, {"properties", {{"answer", {{"type", "boolean"}}}}}, {"required", json::array({"answer"})}}}}}}}}}}}};
        } else {
            ++retries; check(params["requestState"] == "opaque" && params["arguments"] == original["arguments"] &&
                params["inputResponses"]["question"]["content"]["answer"] == true, "MRTR retry changed binding or answer");
            out = {{"result", {{"resultType", "complete"}, {"content", json::array()}, {"isError", false}}}};
        }
        return true;
    };
    const json params = {{"name", "fixture"}, {"arguments", {{"id", 7}}}};
    check(!agent_mcp_remote_call(ask, context, "peer", params, result, error, {}) && starts == 1 && context.execution_control.interaction->pending(), "MRTR did not suspend");
    const auto pending = context.execution_control.interaction->pending();
    check(context.execution_control.interaction->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"answer", true}}}}}}, error), error.c_str());
    check(agent_mcp_remote_call(ask, context, "peer", params, result, error, {}) && starts == 1 && retries == 1, "MRTR repeated original execution");
    agent_tool_context deferred; deferred.execution_control.interaction = std::make_shared<common_agent_interaction_state>();
    const json questions = {{"original", {{"method", "elicitation/create"}, {"params", {{"message", "Confirm"},
        {"requestedSchema", {{"type", "object"}, {"properties", {{"yes", {{"type", "boolean"}}}}}, {"required", json::array({"yes"})}}}}}}}};
    int initial_calls = 0, input_updates = 0, status_reads = 0;
    const agent_mcp_exchange eventual = [&](const std::string & method, const json & input, json & out, auto &, auto) {
        if (method == "tools/call") {
            ++initial_calls; out = {{"result", {{"resultType", "task"}, {"taskId", "eventual"}, {"status", "input_required"}, {"inputRequests", questions}}}};
        } else if (method == "tasks/update") {
            ++input_updates; check(input["inputResponses"].contains("original"), "opaque input key was not translated back");
            out = {{"result", {{"resultType", "complete"}}}};
        } else if (method == "tasks/get") {
            ++status_reads;
            if (status_reads == 1) out = {{"result", {{"resultType", "complete"}, {"taskId", "eventual"}, {"status", "input_required"},
                {"pollIntervalMs", uint64_t(10)}, {"inputRequests", questions}}}};
            else out = {{"result", {{"resultType", "complete"}, {"taskId", "eventual"}, {"status", "completed"},
                {"result", {{"resultType", "complete"}, {"isError", false}, {"content", json::array()}}}}}};
        } else throw std::runtime_error("unexpected eventual-consistency request");
        return true;
    };
    check(!agent_mcp_remote_call(eventual, deferred, "peer", params, result, error, {}), "Task input did not suspend");
    const auto waiting = deferred.execution_control.interaction->pending();
    check(waiting && !waiting->requests.contains("original"), "remote question key was exposed without assignment binding");
    check(deferred.execution_control.interaction->apply(waiting->revision, {{waiting->requests.begin().key(),
        {{"action", "accept"}, {"content", {{"yes", true}}}}}}, error), error.c_str());
    check(agent_mcp_remote_call(eventual, deferred, "peer", params, result, error, std::chrono::steady_clock::now() + std::chrono::seconds(1)), error.c_str());
    check(initial_calls == 1 && input_updates == 1 && status_reads == 2, "eventual acknowledgement repeated input or original execution");
    std::cout << "MCP peer negotiation, remote task completion and cancellation passed\n";
}
