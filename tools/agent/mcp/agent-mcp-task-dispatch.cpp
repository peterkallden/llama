#include "agent-mcp-task-dispatch.h"

bool agent_mcp_task_capability(const agent_mcp_request_context & context) {
    const auto extensions = context.client_capabilities.value("extensions", agent_mcp_json::object());
    return extensions.is_object() && extensions.contains("io.modelcontextprotocol/tasks") &&
        extensions["io.modelcontextprotocol/tasks"].is_object();
}
agent_mcp_json agent_mcp_missing_task_capability(const agent_mcp_json & id) {
    auto response = agent_mcp_make_json_rpc_error(id, -32021, "Tasks client capability is required");
    response["error"]["data"] = {{"requiredCapabilities", {{"extensions", {{"io.modelcontextprotocol/tasks", agent_mcp_json::object()}}}}}};
    return response;
}
void agent_mcp_dispatch_task_request(agent_mcp_task_store * store,
        const agent_mcp_request_context & context, const agent_mcp_json & message, agent_mcp_json & response) {
    const auto id = message.value("id", agent_mcp_json());
    const auto method = message.value("method", "");
    const auto params = message.value("params", agent_mcp_json::object());
    if (!store || (context.modern && (!store->durable() || (method != "tasks/get" && method != "tasks/update" && method != "tasks/cancel")))) {
        response = agent_mcp_make_json_rpc_error(id, -32601, "Task method is unavailable"); return;
    }
    if (context.modern && !agent_mcp_task_capability(context)) { response = agent_mcp_missing_task_capability(id); return; }
    store->refresh();
    if (!context.modern && method == "tasks/list") {
        auto items = agent_mcp_json::array();
        for (const auto & task : store->list(&context.caller)) items.push_back(agent_mcp_render_task_snapshot(task));
        response = agent_mcp_make_json_rpc_result(id, {{"tasks", items}}); return;
    }
    if (!params.contains("taskId") || !params["taskId"].is_string() || params["taskId"].get_ref<const std::string &>().size() > 128) {
        response = agent_mcp_make_json_rpc_error(id, -32602, "taskId must be a bounded string"); return;
    }
    agent_mcp_task_snapshot task;
    auto policy = context.caller;
    if (method == "tasks/cancel") policy.allowed_tools.clear();
    const auto task_id = params["taskId"].get<std::string>();
    if (!store->get(task_id, task, &policy)) {
        response = agent_mcp_make_json_rpc_error(id, context.modern ? -32602 : -32001, "Task is unavailable"); return;
    }
    if (method == "tasks/update") {
        if (!context.modern || !params.contains("inputResponses") || !params["inputResponses"].is_object()) {
            response = agent_mcp_make_json_rpc_error(id, -32602, "inputResponses must be an object"); return;
        }
        std::string error;
        if (!store->update(task_id, params["inputResponses"], context.caller, error)) {
            response = agent_mcp_make_json_rpc_error(id, -32602, error); return;
        }
        response = agent_mcp_make_json_rpc_result(id, {{"resultType", "complete"}}); return;
    }
    if (method == "tasks/cancel") {
        if (!store->cancel(task_id, &policy)) {
            response = agent_mcp_make_json_rpc_error(id, -32603, "Task cancellation could not be recorded"); return;
        }
        if (context.modern) response = agent_mcp_make_json_rpc_result(id, {{"resultType", "complete"}});
        else { store->get(task_id, task, &policy); response = agent_mcp_make_json_rpc_result(id, agent_mcp_render_task_snapshot(task)); }
        return;
    }
    if (!context.modern && method == "tasks/result") {
        if (!store->wait_result(task_id, task, &policy)) response = agent_mcp_make_json_rpc_error(id, -32001, "Task is unavailable");
        else if (task.status == agent_mcp_task_status::cancelled) response = agent_mcp_make_json_rpc_error(id, -32800, "Task cancelled");
        else if (task.protocol_error.is_object()) response = agent_mcp_make_json_rpc_error(id, -32603, "Task execution failed");
        else response = agent_mcp_make_json_rpc_result(id, task.result);
        return;
    }
    if (method == "tasks/get") {
        response = agent_mcp_make_json_rpc_result(id, context.modern ? agent_mcp_render_modern_task(task) : agent_mcp_render_task_snapshot(task)); return;
    }
    response = agent_mcp_make_json_rpc_error(id, -32601, "Unknown task method");
}
