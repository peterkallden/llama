#pragma once
#include "agent-mcp-task.h"
// Shared task wire adapter for HTTP and stdio. It performs no task execution.
bool agent_mcp_task_capability(const agent_mcp_request_context & context);
agent_mcp_json agent_mcp_missing_task_capability(const agent_mcp_json & id);
void agent_mcp_dispatch_task_request(agent_mcp_task_store * store,
    const agent_mcp_request_context & context, const agent_mcp_json & message, agent_mcp_json & response);
