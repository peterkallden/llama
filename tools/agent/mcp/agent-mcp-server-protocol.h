#pragma once

#include "agent-mcp-auth.h"
#include <functional>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <string>

using agent_mcp_json = nlohmann::ordered_json;

bool agent_mcp_read_json_rpc_message(
    FILE * stream,
    agent_mcp_json & message,
    std::string & error);

bool agent_mcp_write_json_rpc_message(
    FILE * stream,
    const agent_mcp_json & message,
    std::string & error);

bool agent_mcp_write_malformed_json_rpc_result(
    FILE * stream,
    const agent_mcp_json & id,
    std::string & error);

agent_mcp_json agent_mcp_make_json_rpc_result(
    const agent_mcp_json & id,
    agent_mcp_json result);

agent_mcp_json agent_mcp_make_json_rpc_error(
    const agent_mcp_json & id,
    int code,
    std::string message);

// Per-request protocol state. Caller policy is supplied by the transport, never metadata.
struct agent_mcp_request_context {
    bool modern = false;
    std::string version;
    std::string transport;
    agent_mcp_caller_policy caller;
    agent_mcp_json client_capabilities = agent_mcp_json::object();
};

bool agent_mcp_normalize_request(const agent_mcp_json & message,
    agent_mcp_request_context & context, agent_mcp_json & rejection);
agent_mcp_json agent_mcp_discover(const std::string & name, const std::string & version,
    bool resources, bool skills = false, bool tasks = false, bool apps_ready = true);
bool agent_mcp_ui_capability(const agent_mcp_request_context & context);
void agent_mcp_adapt_response(const agent_mcp_request_context & context,
    const std::string & method, agent_mcp_json & response);
// Compare encoded HTTP header values to the authoritative request body.
bool agent_mcp_header_matches(const std::string & header, const std::string & body);

using agent_mcp_method_reader = std::function<bool(const agent_mcp_request_context &,
    const std::string &, const agent_mcp_json &, agent_mcp_json &, std::string &)>;
