#include "tools/agent/mcp/agent-mcp-subscription.h"
#include "tools/agent/mcp/agent-mcp-stream.h"
#include "tools/agent/tooling/agent-tool-provider.h"
#include <thread>
#include <iostream>
#include <stdexcept>
using json = agent_mcp_json;
static void check(bool valid, const char * message) { if (!valid) throw std::runtime_error(message); }
static int burst_peer() {
    std::string line;
    while (std::getline(std::cin, line)) {
        const auto input = json::parse(line); const auto method = input.value("method", "");
        if (!input.contains("id")) continue;
        if (method == "subscriptions/listen") {
            const json meta = {{"io.modelcontextprotocol/subscriptionId", input["id"]}};
            std::cout << json{{"jsonrpc", "2.0"}, {"method", "notifications/subscriptions/acknowledged"},
                {"params", {{"_meta", meta}, {"notifications", {{"taskIds", json::array({"owned"})}}}}}}.dump() << std::endl;
            for (int i = 0; i < 100; ++i)
                std::cout << json{{"jsonrpc", "2.0"}, {"method", "notifications/tasks"},
                    {"params", {{"_meta", meta}, {"taskId", "owned"}, {"status", "working"}, {"revision", i}}}}.dump() << std::endl;
        } else {
            json result = {{"resultType", "complete"}};
            if (method == "server/discover") {
                result["supportedVersions"] = json::array({"2026-07-28"}); result["capabilities"] = json::object();
            } else if (method == "tools/list") result["tools"] = json::array();
            std::cout << json{{"jsonrpc", "2.0"}, {"id", input["id"]}, {"result", result}}.dump() << std::endl;
        }
    }
    return 0;
}
int main(int argc, char ** argv) {
    if (argc == 2 && std::string(argv[1]) == "--burst-peer") return burst_peer();
    agent_mcp_request_context context; context.modern = true;
    context.client_capabilities = {{"extensions", {{"io.modelcontextprotocol/tasks", json::object()}}}};
    int revision = 1; bool authorized = true; std::string error; int notifications = 0;
    const auto read = [&](const std::string & method, const json & params, json & out, std::string &) {
        if (!authorized || method != "tasks/get" || params["taskId"] != "owned") return false;
        out = {{"resultType", "complete"}, {"taskId", "owned"}, {"status", revision == 1 ? "working" : "completed"}, {"revision", revision}};
        return true;
    };
    const json filters = {{"taskIds", json::array({"owned"})}, {"promptsListChanged", true}};
    const json request = {{"id", 7}, {"params", {{"notifications", filters}}}};
    agent_mcp_subscription stream;
    check(stream.open(context, request, read, error), "subscription rejected");
    const auto ack = stream.acknowledgement();
    check(ack["params"]["notifications"] == json{{"taskIds", json::array({"owned"})}}, "unsupported filter was advertised");
    agent_mcp_subscription_observer observer(7, filters);
    check(observer.consume(ack, [](const auto &) { return true; }, error), "ack not accepted");
    check(stream.poll(read, [&](const auto &) { ++notifications; return true; }, error) && !notifications, "unchanged snapshot emitted");
    revision = 2;
    check(stream.poll(read, [&](const auto & message) {
        check(observer.consume(message, [](const auto &) { return true; }, error), "notification failed validation"); ++notifications; return true;
    }, error) && notifications == 1, "committed change not emitted");
    check(stream.poll(read, [](const auto &) { return false; }, error), "duplicate emitted to slow consumer");
    revision = 3; check(!stream.poll(read, [](const auto &) { return false; }, error), "backpressure did not close observer");
    authorized = false; check(!stream.poll(read, [](const auto &) { return true; }, error), "revoked source delivered");
    agent_mcp_subscription_observer early(7, filters);
    check(!early.consume({{"jsonrpc", "2.0"}, {"method", "notifications/tasks"}, {"params", {{"_meta", {{"io.modelcontextprotocol/subscriptionId", 7}}}, {"taskId", "owned"}}}}, [](const auto &) { return true; }, error), "notification before acknowledgement accepted");
    check(observer.consume(stream.completion(), [](const auto &) { return true; }, error) && observer.completed(), "graceful close rejected");
    agent_mcp_sse_decoder decoder; int decoded = 0;
    const std::string event = "data: " + ack.dump() + "\r\n\r\n";
    for (char byte : event) check(decoder.feed(&byte, 1, 4096, [&](const auto & value) { check(value == ack, "chunked SSE changed payload"); ++decoded; return true; }, error), "SSE decode failed");
    check(decoded == 1 && !decoder.feed("data: too-long", 14, 4, [](const auto &) { return true; }, error), "SSE bound ignored");
    agent_mcp_stdio_client_config config; config.command_line = {argv[0], "--burst-peer"}; config.probe_modern = true;
    agent_mcp_stdio_client client(config); agent_tool_context caller;
    caller.execution_control.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    check(!client.listen(caller, {{"taskIds", json::array({"owned"})}}, [](const auto & message) {
        if (message.value("method", "") == "notifications/subscriptions/acknowledged") std::this_thread::sleep_for(std::chrono::milliseconds(250));
        return true;
    }, [] { return false; }, error) && error.find("overflow") != std::string::npos, "slow stdio consumer was not bounded");
    std::vector<mcp_agent_tool_definition> tools;
    check(client.list_tools(caller, tools, error), "overflow broke unrelated RPC");
    std::cout << "Subscription filters, ordering, committed snapshots, revocation and backpressure passed\n";
}
