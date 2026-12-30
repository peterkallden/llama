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
    const std::string &, const agent_mcp_json &, agent_daemon_mcp_command &, std::string &, const common_agent_template_library_snapshot * libraries = nullptr);
bool render_agent_daemon_mcp_result(const agent_daemon_mcp_command &,
    const common_agent_daemon_command_result &, agent_mcp_server_tool_result &, std::string &, common_plan_store * plans = nullptr);

class common_agent_daemon_dispatcher;
#include "../mcp/agent-mcp-task.h"
bool submit_agent_daemon_mcp_task(common_agent_daemon_dispatcher &, agent_daemon_mcp_command,
    const agent_mcp_caller_policy &, bool supports_input, std::function<bool(std::string &)>, agent_mcp_task_operation &, std::string &, common_plan_store * plans = nullptr);
