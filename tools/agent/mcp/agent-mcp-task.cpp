#include "agent-mcp-task.h"

agent_mcp_json agent_mcp_render_task_snapshot(const agent_mcp_task_snapshot & s) {
    const bool tool_error = s.status == agent_mcp_task_status::completed && s.result.is_object() && s.result.value("isError", false);
    agent_mcp_json result = {{"taskId", s.task_id}, {"status", tool_error ? "failed" : agent_mcp_task_status_name(s.status)},
        {"createdAt", s.created_at}, {"lastUpdatedAt", s.last_updated_at}, {"ttl", s.ttl_ms}, {"pollInterval", s.poll_interval_ms}};
    if (!s.status_message.empty()) result["statusMessage"] = s.status_message;
    return result;
}
agent_mcp_json agent_mcp_render_modern_task(const agent_mcp_task_snapshot & s, bool creation) {
    agent_mcp_json result = {{"resultType", creation ? "task" : "complete"}, {"taskId", s.task_id},
        {"status", agent_mcp_task_status_name(s.status)}, {"createdAt", s.created_at}, {"lastUpdatedAt", s.last_updated_at},
        {"ttlMs", s.ttl_ms}, {"pollIntervalMs", s.poll_interval_ms}};
    if (!s.status_message.empty()) result["statusMessage"] = s.status_message;
    if (s.status == agent_mcp_task_status::input_required) result["inputRequests"] = s.input_requests;
    if (!creation && s.status == agent_mcp_task_status::completed) result["result"] = s.result;
    if (!creation && s.status == agent_mcp_task_status::failed) result["error"] = s.protocol_error;
    return result;
}
