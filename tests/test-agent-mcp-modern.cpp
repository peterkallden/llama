#include "tools/agent/mcp/agent-mcp-response.h"
#include "tools/agent/mcp/agent-mcp-protocol.h"
#include "tools/agent/mcp/agent-mcp-http-server.h"
#include <stdexcept>
#include <thread>
#include <iostream>

using json = agent_mcp_json;
static void check(bool valid, const char * message) { if (!valid) throw std::runtime_error(message); }
static json metadata(bool ui) {
    return {{"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
        {"io.modelcontextprotocol/clientCapabilities", ui ? json{{"extensions", {{"io.modelcontextprotocol/ui",
            {{"mimeTypes", json::array({"text/html;profile=mcp-app"})}}}}}} : json::object()}};
}
int main() {
    std::string error; agent_mcp_response response; mcp_agent_tool_call_result tool_result;
    check(agent_mcp_parse_response(json::object(), response, error) && response.kind == agent_mcp_response_kind::complete, "legacy response changed");
    const json pending = {{"resultType", "task"}, {"taskId", "opaque"}, {"status", "working"}};
    check(agent_mcp_parse_response(pending, response, error) && response.kind == agent_mcp_response_kind::task, "task not classified");
    check(!parse_mcp_tool_call_result(pending, tool_result, error) && !tool_result.ok, "task mistaken for final success");
    const json input = {{"resultType", "input_required"}, {"requestState", "opaque"}};
    check(agent_mcp_parse_response(input, response, error) && response.kind == agent_mcp_response_kind::input_required, "input not classified");
    check(!parse_mcp_tool_call_result(input, tool_result, error) && !tool_result.ok, "input mistaken for final success");
    for (const json & invalid : {json{{"resultType", "unknown"}}, json{{"resultType", 4}},
            json{{"resultType", "task"}, {"taskId", ""}, {"status", "working"}}, json{{"resultType", "input_required"}}})
        check(!agent_mcp_parse_response(invalid, response, error), "invalid response accepted");

    agent_mcp_server_tool_registry registry;
    agent_mcp_server_tool tool;
    tool.name = "fixture"; tool.description = "Fixture"; tool.ui_metadata = {{"resourceUri", "ui://fixture"}};
    tool.handler = [](const json &, agent_mcp_server_tool_result & result, std::string &) {
        result.content = json::array({{{"type", "text"}, {"text", "text fallback"}}}); return true;
    };
    check(registry.register_tool(tool, error), "fixture registration failed");
    check(agent_mcp_render_tools_list_result(registry)["tools"][0]["_meta"]["ui"] == tool.ui_metadata, "legacy metadata lost");
    check(!agent_mcp_render_tools_list_result(registry, false)["tools"][0].contains("_meta"), "UI included without capability");
    agent_mcp_http_server_options options; options.bearer_token = "fixture-token";
    options.list_resources = [](const auto &, const auto &, json & out, std::string &) { out = {{"resources", json::array()}}; return true; };
    options.read_resource = [](const auto &, const auto & params, json & out, std::string &) {
        out = {{"contents", json::array({{{"uri", params.value("uri", "")}, {"mimeType", "text/html;profile=mcp-app"}, {"text", "<p>fixture</p>"}}})}}; return true;
    };
    agent_mcp_http_server server(registry, options); check(server.bind(error), "bind failed");
    std::thread listener([&] { std::string failure; server.listen(failure); });
    struct stop_guard { agent_mcp_http_server & server; std::thread & listener; ~stop_guard() { server.stop(); listener.join(); } } guard{server, listener};
    httplib::Client client("127.0.0.1", server.port()); client.set_read_timeout(10, 0);
    for (bool ui : {false, true}) {
        httplib::Headers headers = {{"Authorization", "Bearer fixture-token"}, {"MCP-Protocol-Version", "2026-07-28"},
            {"Mcp-Method", "tools/list"}, {"Accept", "application/json, text/event-stream"}};
        json message = {{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/list"}, {"params", {{"_meta", metadata(ui)}}}};
        auto reply = client.Post("/mcp", headers, message.dump(), "application/json");
        check(reply && reply->status == 200, "HTTP tools/list failed");
        auto listed = json::parse(reply->body)["result"]["tools"][0];
        check(listed.contains("_meta") == ui, "HTTP did not negotiate UI metadata");
        if (ui) check(listed["_meta"]["ui"] == tool.ui_metadata, "HTTP UI linkage lost");
        headers.erase("Mcp-Method"); headers.emplace("Mcp-Method", "tools/call"); headers.emplace("Mcp-Name", "fixture");
        message["method"] = "tools/call"; message["params"]["name"] = "fixture";
        reply = client.Post("/mcp", headers, message.dump(), "application/json");
        check(reply && json::parse(reply->body)["result"]["content"][0]["text"] == "text fallback", "text fallback lost");
    }
    auto discovery = agent_mcp_discover("fixture", "1", true);
    check(discovery["capabilities"]["extensions"].contains("io.modelcontextprotocol/ui"), "modern Apps not advertised");
    check(!agent_mcp_discover("fixture", "1", false)["capabilities"].contains("extensions"), "Apps advertised without resources");
    check(!agent_mcp_discover("fixture", "1", true, false, false, false)["capabilities"].contains("extensions"), "Apps advertised without a reader");
    std::cout << "Modern result classification and HTTP Apps projection passed\n";
}
