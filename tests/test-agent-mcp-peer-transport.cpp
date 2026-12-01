#include "tools/agent/tooling/agent-tool-provider.h"
#include <cpp-httplib/httplib.h>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <stdexcept>
#include <thread>
#include <atomic>
#include <iostream>

using json = nlohmann::ordered_json;
static void check(bool valid, const char * message) { if (!valid) throw std::runtime_error(message); }
int main(int argc, char ** argv) {
    check(argc == 2, "stdio fixture executable required");
    std::atomic<int> calls{0}, gets{0};
    httplib::Server server;
    server.Post("/mcp", [&](const httplib::Request & request, httplib::Response & reply) {
        const auto input = json::parse(request.body);
        const auto method = input.at("method").get<std::string>();
        check(request.get_header_value("MCP-Protocol-Version") == "2026-07-28" && request.get_header_value("Mcp-Method") == method, "modern headers missing");
        check(input["params"]["_meta"]["io.modelcontextprotocol/clientInfo"]["name"] == "llama-agent", "client identity missing");
        json result{{"resultType", "complete"}};
        if (method == "server/discover") {
            result["supportedVersions"] = json::array({"2026-07-28"}); result["capabilities"] = {{"tools", json::object()}};
        } else if (method == "tools/list") result["tools"] = json::array({{{"name", "fixture"}, {"inputSchema", {{"type", "object"}}}}});
        else if (method == "tools/call") {
            check(request.get_header_value("Mcp-Name") == "fixture", "tool name header missing");
            ++calls; result = {{"resultType", "task"}, {"taskId", "remote-task"}, {"status", "working"}, {"pollIntervalMs", 10}};
        } else if (method == "tasks/get") {
            check(request.get_header_value("Mcp-Name") == "remote-task", "task routing missing");
            ++gets; result = {{"resultType", "complete"}, {"taskId", "remote-task"}, {"status", "completed"},
                {"result", {{"content", json::array({{{"type", "text"}, {"text", "finished"}}})}, {"isError", false}}}};
        } else if (method == "skills/list") result["skills"] = json::array({{{"uri", "skill://fixture/revision/SKILL.md"}}});
        else if (method == "skills/get") result["skill"] = {{"uri", input["params"]["uri"]}};
        else if (method == "resources/read") result["contents"] = json::array({{{"uri", input["params"]["uri"]}, {"text", "skill instructions"}}});
        else throw std::runtime_error("unexpected fixture method");
        reply.set_content(json{{"jsonrpc", "2.0"}, {"id", input["id"]}, {"result", result}}.dump(), "application/json");
    });
    const int port = server.bind_to_any_port("127.0.0.1"); check(port > 0, "fixture bind failed");
    std::thread listener([&] { server.listen_after_bind(); });
    struct guard { httplib::Server & server; std::thread & listener; ~guard() { server.stop(); listener.join(); } } stop{server, listener};
    agent_mcp_http_client_config config; config.url = "http://127.0.0.1:" + std::to_string(port) + "/mcp"; config.probe_modern = true;
    agent_mcp_http_client http(config);
    agent_tool_context context; std::string error; std::vector<mcp_agent_tool_definition> tools;
    check(http.list_tools(context, tools, error) && tools.size() == 1, "modern tool discovery failed");
    mcp_agent_tool_call_result outcome;
    check(http.call_tool(context, tools[0], "{}", outcome, error) && outcome.ok && outcome.text_content == "finished", "remote Task did not produce final tool result");
    check(calls == 1 && gets == 1, "tool was replayed");
    json skills;
    check(http.protocol_request(context, "skills/list", json::object(), skills, error) && skills["skills"].size() == 1, "Skills discovery failed");
    const auto uri = skills["skills"][0]["uri"].get<std::string>();
    check(http.protocol_request(context, "skills/get", {{"uri", uri}}, skills, error), "Skill lookup failed");
    mcp_agent_resource_read_result resource;
    check(http.read_resource(uri, resource, error) && resource.text_content == "skill instructions", "Skill resource not read");
    check(!http.protocol_request(context, "tools/call", {{"name", "not-allowed"}}, skills, error) && calls == 1, "host protocol seam bypassed tool validation");

    agent_mcp_stdio_client_config stdio_config;
    stdio_config.command_line = {argv[1], "--backend", "in-memory", "--plan-backend", "in-memory"};
    stdio_config.probe_modern = true;
    agent_mcp_stdio_client stdio(stdio_config);
    check(stdio.list_tools(context, tools, error) && !tools.empty(), "modern stdio discovery failed");
    check(stdio.protocol_request(context, "skills/list", json::object(), skills, error) && skills["skills"].is_array(), "modern stdio Skills failed");
    std::cout << "Modern HTTP/stdin discovery, Skills reads and remote Task lifecycle passed\n";
}
