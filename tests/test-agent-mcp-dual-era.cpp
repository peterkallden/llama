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
    assert(agent_mcp_header_matches("=?base64?IHBhZGRlZCA=?=", " padded "));
    assert(!agent_mcp_header_matches(" padded ", " padded "));
    assert(!agent_mcp_header_matches("=?base64?invalid?=", "invalid"));
    FILE * input = std::tmpfile(), * output = std::tmpfile();
    assert(input && output);
    std::string error;
    assert(agent_mcp_write_json_rpc_message(input, request("server/discover"), error));
    assert(agent_mcp_write_json_rpc_message(input, request("tools/list"), error));
    std::rewind(input);
    agent_mcp_stdio_server stdio({});
    assert(stdio.run(input, output, stderr) == 0);
    std::rewind(output);
    json response;
    assert(agent_mcp_read_json_rpc_message(output, response, error));
    assert(response["result"]["resultType"] == "complete" && response["result"]["cacheScope"] == "private");
    assert(!response["result"]["capabilities"].contains("tasks"));
    assert(agent_mcp_read_json_rpc_message(output, response, error));
    assert(response["result"]["tools"].empty());
    std::fclose(input); std::fclose(output);

    agent_mcp_http_server_options options;
    options.bearer_token = "test-only";
    agent_mcp_http_server http({}, options);
    assert(http.bind(error));
    std::thread listener([&] { std::string failure; http.listen(failure); });
    httplib::Client client("127.0.0.1", http.port());
    httplib::Headers headers = {{"Authorization", "Bearer test-only"}, {"MCP-Protocol-Version", "2026-07-28"},
        {"Mcp-Method", "server/discover"}, {"Accept", "application/json, text/event-stream"}};
    auto result = client.Post("/mcp", headers, request("server/discover").dump(), "application/json");
    assert(result && result->status == 200 && !result->has_header("Mcp-Session-Id"));
    assert(json::parse(result->body)["result"]["ttlMs"] == 0);
    result = client.Post("/mcp", headers, request("tools/list").dump(), "application/json");
    assert(result && result->status == 400 && json::parse(result->body)["error"]["code"] == -32020);
    headers.erase("Mcp-Method"); headers.emplace("Mcp-Method", "unknown");
    result = client.Post("/mcp", headers, request("unknown").dump(), "application/json");
    assert(result && result->status == 404);
    headers.erase("Authorization");
    result = client.Post("/mcp", headers, request("unknown").dump(), "application/json");
    assert(result && result->status == 401);
    http.stop(); listener.join();
}
