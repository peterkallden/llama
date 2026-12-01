#include "agent-mcp-task-bridge.h"
#include "agent-mcp-agent-tools.h"
#include "agent-mcp-task.h"
#include "common/base64.hpp"
#include <algorithm>
#include <cstdlib>
#include <cctype>

namespace {
agent_mcp_json modern_metadata() {
    return {{"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
        {"io.modelcontextprotocol/clientCapabilities", {{"extensions", {{"io.modelcontextprotocol/tasks", agent_mcp_json::object()}}}}}};
}
std::string header_value(const std::string & value) {
    if ((!value.empty() && (value.front() == ' ' || value.back() == ' ' || value.front() == '\t' || value.back() == '\t')) ||
            value.rfind("=?base64?", 0) == 0 || std::any_of(value.begin(), value.end(), [](unsigned char ch) { return ch < 32 || ch > 126; }))
        return "=?base64?" + base64::encode(value) + "?=";
    return value;
}
}
agent_mcp_task_bridge::agent_mcp_task_bridge(agent_host_mcp_provider_config provider)
    : provider_(std::move(provider)), transport_(make_agent_mcp_httplib_transport()) {}

bool agent_mcp_task_bridge::exchange(agent_mcp_json message, bool modern, const std::string & session,
        agent_mcp_json & reply, agent_mcp_http_response & http, std::string & error) {
    const auto id = agent_mcp_new_operation_id(); message["id"] = id;
    const auto method = message.value("method", "");
    const auto params = message.value("params", agent_mcp_json::object());
    agent_mcp_http_request request; request.url = provider_.url;
    request.connect_timeout_ms = provider_.connect_timeout_ms ? provider_.connect_timeout_ms : 5000;
    request.request_timeout_ms = provider_.request_timeout_ms ? provider_.request_timeout_ms : 30000;
    request.max_result_bytes = provider_.max_result_bytes ? provider_.max_result_bytes : 1024 * 1024;
    request.headers = {{"Authorization", "Bearer " + token_}, {"Content-Type", "application/json"},
        {"Accept", "application/json, text/event-stream"}};
    if (modern) {
        request.headers["MCP-Protocol-Version"] = "2026-07-28"; request.headers["Mcp-Method"] = method;
        if (method == "tools/call") request.headers["Mcp-Name"] = header_value(params.value("name", ""));
        if (method == "tasks/get" || method == "tasks/update" || method == "tasks/cancel")
            request.headers["Mcp-Name"] = header_value(params.value("taskId", ""));
    } else if (!session.empty()) {
        request.headers["MCP-Protocol-Version"] = "2025-11-25"; request.headers["Mcp-Session-Id"] = session;
    }
    request.body = message.dump();
    if (!transport_->post(request, http, error)) { error = "Task provider transport failed"; return false; }
    reply = agent_mcp_json::parse(http.body, nullptr, false);
    if (!reply.is_object()) { error = "Task provider returned invalid JSON"; return false; }
    if (reply.contains("jsonrpc") && reply.value("id", agent_mcp_json()) != id) { error = "Task provider response identity mismatch"; return false; }
    return true;
}
bool agent_mcp_task_bridge::initialize(std::string & error) try {
    if (!provider_.enabled || provider_.transport != "http" || provider_.auth.type != "bearer" || provider_.auth.token_env.empty()) {
        error = "Task provider must be an enabled HTTP provider with bearer authentication"; return false;
    }
    const auto * token = std::getenv(provider_.auth.token_env.c_str());
    if (!token || !*token) { error = "Task provider credential reference is unavailable"; return false; }
    token_ = token;
    agent_mcp_json reply; agent_mcp_http_response http;
    if (!exchange({{"jsonrpc", "2.0"}, {"method", "server/discover"}, {"params", {{"_meta", modern_metadata()}}}},
            true, "", reply, http, error) || http.status != 200 || !reply.contains("result") ||
            !reply["result"].value("capabilities", agent_mcp_json::object()).value("extensions", agent_mcp_json::object()).contains("io.modelcontextprotocol/tasks")) {
        error = "Task provider does not expose a ready modern Tasks backend"; return false;
    }
    if (!exchange({{"jsonrpc", "2.0"}, {"method", "tools/list"}, {"params", {{"_meta", modern_metadata()}}}},
            true, "", reply, http, error) || http.status != 200 || !reply.contains("result") || !reply["result"].contains("tools")) { error = "Task provider tools discovery failed"; return false; }
    operations_.clear();
    for (const auto & tool : reply["result"]["tools"]) {
        const auto name = tool.value("name", "");
        if (agent_mcp_is_agent_tool(name) && (provider_.allowed_tools.empty() ||
                std::find(provider_.allowed_tools.begin(), provider_.allowed_tools.end(), name) != provider_.allowed_tools.end())) operations_.push_back(name);
    }
    if (operations_.empty()) { error = "Task provider has no authorized agent operations"; return false; }
    return true;
}
catch (...) { error = "Task provider discovery returned an invalid response"; return false; }
bool agent_mcp_task_bridge::legacy_session(const agent_mcp_request_context & context,
        std::string & session, std::string & error, bool reset) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto capabilities = context.client_capabilities.dump();
    if (!reset && !session_.empty() && capabilities_ == capabilities) { session = session_; return true; }
    agent_mcp_json reply; agent_mcp_http_response http;
    if (!exchange({{"jsonrpc", "2.0"}, {"method", "initialize"}, {"params", {{"protocolVersion", "2025-11-25"},
            {"capabilities", context.client_capabilities}, {"clientInfo", {{"name", "llama-agent-task-bridge"}, {"version", "1"}}}}}},
            false, "", reply, http, error) || http.status != 200 || !reply.contains("result")) return false;
    session_.clear();
    for (const auto & h : http.headers) {
        auto name = h.first;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (name == "mcp-session-id") session_ = h.second;
    }
    if (session_.empty()) { error = "Task provider did not establish its legacy session"; return false; }
    capabilities_ = capabilities; session = session_; return true;
}
bool agent_mcp_task_bridge::forward(const agent_mcp_request_context & context, const agent_mcp_json & message,
        agent_mcp_json & response, std::string & error) try {
    const auto method = message.value("method", "");
    const auto params = message.value("params", agent_mcp_json::object());
    if (method == "tools/call" && std::find(operations_.begin(), operations_.end(), params.value("name", "")) == operations_.end()) {
        response = agent_mcp_make_json_rpc_error(message.value("id", agent_mcp_json()), -32602, "Agent operation is unavailable"); return true;
    }
    auto outgoing = message;
    if (context.modern) outgoing["params"]["_meta"] = {{"io.modelcontextprotocol/protocolVersion", context.version},
        {"io.modelcontextprotocol/clientCapabilities", context.client_capabilities}};
    std::string session;
    if (!context.modern && !legacy_session(context, session, error)) return false;
    agent_mcp_http_response http;
    if (!exchange(outgoing, context.modern, session, response, http, error)) return false;
    // Only control operations may retry after a daemon restart. Never resubmit tools/call.
    if (!context.modern && method.rfind("tasks/", 0) == 0 && !response.contains("jsonrpc") && http.status == 404) {
        if (!legacy_session(context, session, error, true) || !exchange(outgoing, false, session, response, http, error)) return false;
    }
    if (!response.contains("jsonrpc") || (!response.contains("result") && !response.contains("error"))) {
        error = "Task provider request was rejected"; return false;
    }
    response["id"] = message.value("id", agent_mcp_json()); return true;
}

catch (...) { error = "Task provider returned an invalid response"; return false; }
