#pragma once
#include "agent-daemon-adapter.h"
#include "../mcp/agent-mcp-server-tool-registry.h"
#include "../mcp/agent-mcp-auth.h"

// Both synchronous calls and task admission use this same validated command builder.
struct agent_daemon_mcp_command {
    common_agent_daemon_command command;
    std::string operation;
    std::string thinking_mode;
};
bool prepare_agent_daemon_mcp_command(const daemon_options &, const agent_mcp_caller_policy &,
    const std::string &, const agent_mcp_json &, agent_daemon_mcp_command &, std::string &);
bool render_agent_daemon_mcp_result(const agent_daemon_mcp_command &,
    const common_agent_daemon_command_result &, agent_mcp_server_tool_result &, std::string &);
