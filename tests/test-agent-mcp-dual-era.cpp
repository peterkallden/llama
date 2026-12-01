#include "tools/agent/mcp/agent-mcp-server-protocol.h"
#include "tools/agent/mcp/agent-mcp-stdio-server.h"
#include "tools/agent/mcp/agent-mcp-http-server.h"
#include "tools/agent/mcp/agent-mcp-protocol.h"
#include <cassert>
#include <thread>

using json = agent_mcp_json;
static json request(const std::string & method) {
    return {{"jsonrpc", "2.0"}, {"id", 1}, {"method", method}, {"params", {{"_meta", {
        {"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
        {"io.modelcontextprotocol/clientCapabilities", json::object()}}}}}};
}
int main() {
    agent_mcp_request_context context;
    json rejection;
    auto message = request("server/discover");
    assert(agent_mcp_normalize_request(message, context, rejection) && context.modern);
    message["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = "2099-01-01";
    assert(!agent_mcp_normalize_request(message, context, rejection));
    assert(rejection["error"]["code"] == -32022 && rejection["error"]["data"]["supported"].size() == 4);
    for (const auto * version : {"2024-11-05", "2025-06-18", "2025-11-25"}) {
        assert(common_mcp_negotiate_protocol_version(version) == version);
        assert(agent_mcp_normalize_request({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"},
            {"params", {{"protocolVersion", version}}}}, context, rejection) && !context.modern);
    }
    assert(std::string(common_mcp_default_protocol_version()) == "2025-06-18");
    assert(!agent_mcp_normalize_request({{"jsonrpc", "2.0"}, {"id", 1}, {"method", "resources/read"},
        {"params", {{"uri", 42}}}}, context, rejection) && rejection["error"]["code"] == -32602);

    assert(agent_mcp_header_matches("=?base64?IHBhZGRlZCA=?=", " padded "));
    assert(!agent_mcp_header_matches(" padded ", " padded "));
    assert(!agent_mcp_header_matches("=?base64?invalid?=", "invalid"));
    FILE * input = std::tmpfile(), * output = std::tmpfile();
    assert(input && output);
    std::string error;
    assert(agent_mcp_write_json_rpc_message(input, request("server/discover"), error));
    assert(agent_mcp_write_json_rpc_message(input, request("tools/list"), error));
    for (const auto * version : {"2024-11-05", "2025-06-18", "2025-11-25"}) {
        assert(agent_mcp_write_json_rpc_message(input, {{"jsonrpc", "2.0"}, {"id", 2}, {"method", "initialize"},
            {"params", {{"protocolVersion", version}, {"capabilities", {{"experimental", {{"marker", version}}}}}}}}, error));
        assert(agent_mcp_write_json_rpc_message(input, {{"jsonrpc", "2.0"}, {"id", 3}, {"method", "resources/list"}}, error));
    }
    std::rewind(input);
    const auto list_resources = [](const agent_mcp_request_context & request, const json &, json & result, std::string &) {
        result = {{"resources", json::array()}, {"version", request.version}, {"transport", request.transport}, {"capabilities", request.client_capabilities}}; return true;
    };
    agent_mcp_stdio_server_options stdio_options; stdio_options.list_resources = list_resources;
    agent_mcp_stdio_server stdio({}, stdio_options);
    assert(stdio.run(input, output, stderr) == 0);
    std::rewind(output);
    json response;
    assert(agent_mcp_read_json_rpc_message(output, response, error));
    assert(response["result"]["resultType"] == "complete" && response["result"]["cacheScope"] == "private");
    assert(!response["result"]["capabilities"].contains("tasks"));
    assert(agent_mcp_read_json_rpc_message(output, response, error));
    assert(response["result"]["tools"].empty());
    for (const auto * version : {"2024-11-05", "2025-06-18", "2025-11-25"}) {
        assert(agent_mcp_read_json_rpc_message(output, response, error));
        assert(response["result"]["protocolVersion"] == version && !response["result"].contains("resultType"));
        assert(agent_mcp_read_json_rpc_message(output, response, error));
        assert(response["result"]["version"] == version && response["result"]["transport"] == "stdio");
        assert(response["result"]["capabilities"]["experimental"]["marker"] == version);
    }
    std::fclose(input); std::fclose(output);

    agent_mcp_http_server_options options;
    options.bearer_token = "test-only";
    options.list_resources = list_resources;
    agent_mcp_http_server http({}, options);
    assert(http.bind(error));
    std::thread listener([&] { std::string failure; http.listen(failure); });
    httplib::Client client("127.0.0.1", http.port());
    httplib::Headers headers = {{"Authorization", "Bearer test-only"}, {"MCP-Protocol-Version", "2026-07-28"},
        {"Mcp-Method", "server/discover"}, {"Accept", "application/json, text/event-stream"}};
    auto result = client.Post("/mcp", headers, request("server/discover").dump(), "application/json");
    assert(result && result->status == 200 && !result->has_header("Mcp-Session-Id"));
    assert(json::parse(result->body)["result"]["ttlMs"] == 0);
    auto modern_get = client.Get("/mcp", headers);
    auto modern_delete = client.Delete("/mcp", headers);
    assert(modern_get && modern_get->status == 405 && modern_get->get_header_value("Allow") == "POST");
    assert(modern_delete && modern_delete->status == 405);

    result = client.Post("/mcp", headers, request("tools/list").dump(), "application/json");
    assert(result && result->status == 400 && json::parse(result->body)["error"]["code"] == -32020);
    headers.erase("Mcp-Method"); headers.emplace("Mcp-Method", "unknown");
    result = client.Post("/mcp", headers, request("unknown").dump(), "application/json");
    assert(result && result->status == 404);
    auto unsupported = request("server/discover");
    unsupported["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = "2099-01-01";
    auto future_headers = headers;
    future_headers.erase("Mcp-Method"); future_headers.emplace("Mcp-Method", "server/discover");
    future_headers.erase("MCP-Protocol-Version"); future_headers.emplace("MCP-Protocol-Version", "2099-01-01");
    result = client.Post("/mcp", future_headers, unsupported.dump(), "application/json");
    assert(result && result->status == 400 && json::parse(result->body)["error"]["code"] == -32022);
    std::string last_session;
    for (const auto * version : {"2024-11-05", "2025-06-18", "2025-11-25"}) {
        const json initialize = {{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"}, {"params", {{"protocolVersion", version}, {"capabilities", {{"experimental", {{"marker", version}}}}}}}};
        result = client.Post("/mcp", httplib::Headers{{"Authorization", "Bearer test-only"}}, initialize.dump(), "application/json");
        assert(result && result->status == 200 && json::parse(result->body)["result"]["protocolVersion"] == version);
        const auto session = result->get_header_value("Mcp-Session-Id");
        last_session = session;
        result = client.Post("/mcp", httplib::Headers{{"Authorization", "Bearer test-only"}, {"Mcp-Session-Id", session},
            {"MCP-Protocol-Version", version}}, json{{"jsonrpc", "2.0"}, {"id", 2}, {"method", "resources/list"}}.dump(), "application/json");
        assert(result && result->status == 200 && !json::parse(result->body)["result"].contains("resultType"));
        assert(json::parse(result->body)["result"]["version"] == version && json::parse(result->body)["result"]["transport"] == "http");
        assert(json::parse(result->body)["result"]["capabilities"]["experimental"]["marker"] == version);
    }
    agent_mcp_caller_policy changed_policy; changed_policy.namespace_id = "changed-scope";
    http.replace_default_policy(changed_policy);
    result = client.Post("/mcp", httplib::Headers{{"Authorization", "Bearer test-only"}, {"Mcp-Session-Id", last_session},
        {"MCP-Protocol-Version", "2025-11-25"}}, json{{"jsonrpc", "2.0"}, {"id", 2}, {"method", "resources/list"}}.dump(), "application/json");
    assert(result && result->status == 403);
    headers.erase("Authorization");
    result = client.Post("/mcp", headers, request("unknown").dump(), "application/json");
    assert(result && result->status == 401);
    http.stop(); listener.join();
}
