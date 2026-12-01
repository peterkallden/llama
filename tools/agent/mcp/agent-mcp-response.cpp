#include "agent-mcp-response.h"

bool agent_mcp_parse_response(const nlohmann::ordered_json & value,
        agent_mcp_response & response, std::string & error) {
    response = {};
    error.clear();
    if (!value.is_object() || (value.contains("resultType") && !value["resultType"].is_string())) {
        error = "MCP result must be an object with a string resultType"; return false;
    }
    const auto type = value.value("resultType", "complete");
    if (type == "complete") response.kind = agent_mcp_response_kind::complete;
    else if (type == "task") {
        if (!value.contains("taskId") || !value["taskId"].is_string() || value["taskId"].get_ref<const std::string &>().empty() ||
                value["taskId"].get_ref<const std::string &>().size() > 1024 || !value.contains("status") || !value["status"].is_string()) {
            error = "Invalid MCP task result"; return false;
        }
        const auto status = value["status"].get<std::string>();
        if (status != "working" && status != "input_required" && status != "completed" && status != "failed" && status != "cancelled") {
            error = "Invalid MCP task status"; return false;
        }
        response.kind = agent_mcp_response_kind::task;
    } else if (type == "input_required") {
        if ((!value.contains("inputRequests") && !value.contains("requestState")) ||
                (value.contains("inputRequests") && (!value["inputRequests"].is_object() || value["inputRequests"].size() > 32)) ||
                (value.contains("requestState") && (!value["requestState"].is_string() || value["requestState"].get_ref<const std::string &>().size() > 65536))) {
            error = "Invalid MCP input-required result"; return false;
        }
        response.kind = agent_mcp_response_kind::input_required;
    } else { error = "Unsupported MCP resultType"; return false; }
    response.value = value;
    return true;
}
