#pragma once
// Source-compatible MCP facade over the shared host operation lane.
#include "agent-mcp-server-protocol.h"
#include "../runtime/agent-operation-store.h"
using agent_mcp_task_status = agent_operation_status;
using agent_mcp_task_snapshot = agent_operation_snapshot;
using agent_mcp_task_completion = agent_operation_completion;
using agent_mcp_task_operation = agent_operation_observer;
using agent_mcp_task_store = agent_operation_store;
inline const char * agent_mcp_task_status_name(agent_mcp_task_status status) { return agent_operation_status_name(status); }
inline std::string agent_mcp_new_operation_id() { return agent_new_operation_id(); }
inline std::string agent_mcp_task_request_fingerprint(const std::string & tool, const agent_mcp_json & args) {
    return agent_operation_request_fingerprint("tools/call", tool, args);
}
// The canonical outcome remains unchanged; only the wire projection differs by era.
agent_mcp_json agent_mcp_render_task_snapshot(const agent_mcp_task_snapshot & snapshot);
agent_mcp_json agent_mcp_render_modern_task(const agent_mcp_task_snapshot & snapshot, bool creation = false);
