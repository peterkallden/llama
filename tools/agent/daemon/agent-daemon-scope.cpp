#include "agent-daemon-scope.h"
#include "agent-daemon-service.h"
#include <algorithm>

bool common_agent_daemon_bind_caller_command(common_agent_daemon_command & command,
        const agent_caller_policy & policy, std::string & error) {
    if (!command.tool) { error.clear(); return true; }
    auto & tool = *command.tool;
    if (policy.caller_id.empty() || policy.namespace_id.empty() || tool.session.namespace_id != policy.namespace_id ||
            (!policy.allow_project_selection && tool.project_id != policy.project_id)) {
        error = "Daemon command does not match the transport caller scope"; return false;
    }
    const bool host_control = tool.tool_name == "_host.project.sources" || tool.tool_name == "_host.interactions";
    if (host_control && tool.mcp_app_call) {
        error = "MCP Apps cannot invoke private host controls"; return false;
    }
    const auto & checked_tool = tool.mcp_app_call ? tool.mcp_app_tool_name : tool.tool_name;
    if (!host_control && !policy.allowed_tools.empty() &&
            std::find(policy.allowed_tools.begin(), policy.allowed_tools.end(), checked_tool) == policy.allowed_tools.end()) {
        error = "Daemon caller policy does not allow the requested tool"; return false;
    }
    if (!policy.tool_profile.empty()) tool.tool_profile = policy.tool_profile;
    tool.allow_policy_gated_writes = policy.allow_writes && tool.allow_policy_gated_writes.value_or(false);
    tool.authenticated_caller = policy;
    // Bind controls to the selected project, not the token's optional default.
    tool.authenticated_caller->project_id = tool.project_id;
    error.clear(); return true;
}
