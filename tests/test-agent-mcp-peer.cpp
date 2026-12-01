#include "tools/agent/mcp/agent-mcp-peer.h"
#include "tools/agent/tooling/agent-tool-provider.h"
#include <stdexcept>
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
    std::cout << "MCP peer negotiation, remote task completion and cancellation passed\n";
}
