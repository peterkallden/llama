#include "tools/agent/mcp/agent-mcp-response.h"
#include "tools/agent/mcp/agent-mcp-protocol.h"
#include "tools/agent/mcp/agent-mcp-http-server.h"
#include "tools/agent/mcp/agent-mcp-stdio-server.h"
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
    tool.input_schema_json = R"({"type":"object","additionalProperties":false,"properties":{"limit":{"type":"integer","minimum":1,"maximum":8},"mode":{"type":"string","enum":["read","inspect"]},"items":{"type":"array","maxItems":1,"items":{"type":"object","required":["name"],"properties":{"name":{"type":"string"}}}}}})";
    tool.handler = [](const json &, agent_mcp_server_tool_result & result, std::string &) {
        result.content = json::array({{{"type", "text"}, {"text", "text fallback"}}}); return true;
    };
    check(registry.register_tool(tool, error), "fixture registration failed");
    check(agent_mcp_render_tools_list_result(registry)["tools"][0]["_meta"]["ui"] == tool.ui_metadata, "legacy metadata lost");
    check(!agent_mcp_render_tools_list_result(registry, false)["tools"][0].contains("_meta"), "UI included without capability");
    const std::vector<std::pair<json, std::string>> invalid_arguments = {
        {json{{"limit", 10}}, "maximum 8"},
        {json{{"limit", 0}}, "minimum 1"},
        {json{{"limit", "PRIVATE-INPUT"}}, "expected \"integer\", received string"},
        {json{{"mode", "PRIVATE-INPUT"}}, "expected one of [\"read\",\"inspect\"]"},
        {json{{"items", json::array({json::object()})}}, "items[0].name"},
        {json{{"items", json::array({json::object(), json::object()})}}, "maximum 1"},
        {json{{"unexpected", "PRIVATE-INPUT"}}, "unexpected contract field: unexpected"},
    };
    const auto validate_error = [&](const json & result, const std::string & expected) {
        check(result.value("isError", false), "validation did not fail");
        const auto text = result["content"][0]["text"].get<std::string>();
        check(text.find(expected) != std::string::npos, "validation constraint lost");
        check(result.dump().find("PRIVATE-INPUT") == std::string::npos, "argument value leaked");
    };
    for (bool modern : {false, true}) {
        FILE * input_file = std::tmpfile(), * output_file = std::tmpfile();
        check(input_file && output_file, "temporary stdio files failed");
        if (!modern) check(agent_mcp_write_json_rpc_message(input_file, {{"jsonrpc", "2.0"}, {"id", 0}, {"method", "initialize"},
            {"params", {{"protocolVersion", "2025-06-18"}, {"capabilities", json::object()}}}}, error), "initialize write failed");
        for (const auto & invalid : invalid_arguments) {
            json params = {{"name", "fixture"}, {"arguments", invalid.first}};
            if (modern) params["_meta"] = metadata(false);
            check(agent_mcp_write_json_rpc_message(input_file, {{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tools/call"}, {"params", params}}, error), "validation request write failed");
        }
        std::rewind(input_file);
        agent_mcp_stdio_server stdio(registry);
        check(stdio.run(input_file, output_file, stderr) == 0, "stdio validation failed");
        std::rewind(output_file);
        json reply;
        if (!modern) check(agent_mcp_read_json_rpc_message(output_file, reply, error), "initialize read failed");
        for (const auto & invalid : invalid_arguments) {
            check(agent_mcp_read_json_rpc_message(output_file, reply, error), "validation response read failed");
            validate_error(reply["result"], invalid.second);
        }
        std::fclose(input_file); std::fclose(output_file);
    }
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
    for (const auto & invalid : invalid_arguments) {
        const httplib::Headers headers = {{"Authorization", "Bearer fixture-token"}, {"MCP-Protocol-Version", "2026-07-28"},
            {"Mcp-Method", "tools/call"}, {"Mcp-Name", "fixture"}, {"Accept", "application/json, text/event-stream"}};
        const json message = {{"jsonrpc", "2.0"}, {"id", 2}, {"method", "tools/call"},
            {"params", {{"name", "fixture"}, {"arguments", invalid.first}, {"_meta", metadata(false)}}}};
        const auto reply = client.Post("/mcp", headers, message.dump(), "application/json");
        check(reply && reply->status == 200, "HTTP validation response failed");
        validate_error(json::parse(reply->body)["result"], invalid.second);
    }
    auto discovery = agent_mcp_discover("fixture", "1", true);
    check(discovery["capabilities"]["extensions"].contains("io.modelcontextprotocol/ui"), "modern Apps not advertised");
    check(!agent_mcp_discover("fixture", "1", false)["capabilities"].contains("extensions"), "Apps advertised without resources");
    check(!agent_mcp_discover("fixture", "1", true, false, false, false)["capabilities"].contains("extensions"), "Apps advertised without a reader");
    std::cout << "Modern result classification and HTTP Apps projection passed\n";
}
