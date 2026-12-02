#pragma once

#include "agent-mcp-response.h"
#include <chrono>
#include <functional>
#include <optional>
#include <string>

struct agent_tool_context;
using agent_mcp_deadline = std::optional<std::chrono::steady_clock::time_point>;
using agent_mcp_exchange = std::function<bool(const std::string &, const nlohmann::ordered_json &,
    nlohmann::ordered_json &, std::string &, agent_mcp_deadline)>;

bool agent_mcp_host_protocol_method(const std::string & method);

// Common wire policy for existing client transports. No sockets, execution or storage.
nlohmann::ordered_json agent_mcp_client_metadata();
nlohmann::ordered_json agent_mcp_modern_params(const nlohmann::ordered_json & params);
std::string agent_mcp_encode_header_name(const std::string & name);
// Modern discovery is read-only. A legacy reply selects initialization, never a tool replay.
bool agent_mcp_probe_peer(const agent_mcp_exchange & exchange, bool & modern,
    nlohmann::ordered_json & capabilities, std::string & error, agent_mcp_deadline deadline);
bool agent_mcp_complete_remote_call(const agent_mcp_exchange & exchange, const agent_tool_context & context,
    const nlohmann::ordered_json & initial, nlohmann::ordered_json & result, std::string & error,
    agent_mcp_deadline deadline);

// Execute or resume exactly one host-bound original call. A pending form is
// retained by the assignment and returns false; it is never a terminal tool error.
bool agent_mcp_remote_call(const agent_mcp_exchange &, const agent_tool_context &,
    const std::string & peer, const nlohmann::ordered_json & params,
    nlohmann::ordered_json & result, std::string & error, agent_mcp_deadline);
