#include "agent-host-operation-control.h"
#include "../daemon/agent-daemon-adapter.h"
#include <stdexcept>

namespace {
using json = agent_operation_json;
json render(const agent_operation_snapshot & snapshot) {
    const bool application_error = snapshot.status == agent_operation_status::completed &&
        snapshot.result.is_object() && snapshot.result.value("isError", false);
    json result = {{"task_id", snapshot.task_id}, {"session_id", snapshot.session_id}, {"turn_id", snapshot.turn_id},
        {"status", application_error ? "failed" : agent_operation_status_name(snapshot.status)}, {"message", snapshot.status_message},
        {"interaction_revision", snapshot.interaction_revision},
        {"interaction_origin", common_agent_interaction_origin_name(snapshot.interaction_origin)},
        {"input_requests", snapshot.input_requests}, {"poll_interval_ms", snapshot.poll_interval_ms}};
    if (!snapshot.result.is_null()) result["result"] = snapshot.result;
    if (!snapshot.protocol_error.is_null()) result["error"] = snapshot.protocol_error;
    return result;
}
}
bool agent_host_operation_control(agent_host_operation_service & service, const daemon_options & options,
        const common_agent_daemon_tool_payload & payload, agent_tool_result & result, std::string & error) {
    result = {}; result.tool_name = payload.tool_name;
    try {
        if (!payload.authenticated_caller || payload.mcp_app_call || payload.arguments_json.size() > 65536)
            throw std::runtime_error("Host interaction control requires a scoped first-party caller");
        const auto input = json::parse(payload.arguments_json);
        if (!input.is_object()) throw std::runtime_error("Interaction control arguments must be an object");
        const auto & owner = *payload.authenticated_caller;
        const auto & session = payload.session.session_id;
        const auto operation = input.at("operation").get<std::string>();
        agent_operation_snapshot snapshot;
        if (operation == "submit") {
            if (!owner.tool_profile.empty() && owner.tool_profile != options.tool_profile)
                throw std::runtime_error("Caller profile requires a matching host assignment profile");
            // Bound admission retries cannot replay an expired execution later.
            if (!input.at("created_at_ms").is_number_integer()) throw std::runtime_error("created_at_ms must be an integer");
            const auto created = input.at("created_at_ms").get<int64_t>();
            const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            if (created < 0 || created > now || now - created > 300000)
                throw std::runtime_error("Assignment submission expired; inspect its existing status before starting new work");
            auto request = input.at("turn");
            if (!request.is_object()) throw std::runtime_error("Assignment turn must be an object");
            request["command"] = "run_turn";
            request["namespace_id"] = owner.namespace_id;
            request["project_id"] = owner.project_id;
            request["session_id"] = session;
            request["_caller_allowed_tools"] = owner.allowed_tools;
            request["_caller_allow_policy_gated_writes"] = owner.allow_writes &&
                payload.allow_policy_gated_writes.value_or(false) && !payload.read_only_only;
            common_agent_daemon_command command;
            if (!parse_agent_daemon_command(request, options, common_agent_runtime_host_mode::agent, command, error) || !command.turn)
                throw std::runtime_error(error.empty() ? "Invalid host assignment" : error);
            if (!service.submit(std::move(command), owner,
                    agent_operation_request_fingerprint("native", "assignment", {{"turn", request}, {"created", created}}), snapshot, error))
                throw std::runtime_error(error);
        } else {
            const auto id = input.at("task_id").get<std::string>();
            if (operation == "respond") {
                if (!service.respond(id, owner, session, input.at("responses"), error)) throw std::runtime_error(error);
            } else if (operation == "review") {
                if (!owner.allow_writes || payload.read_only_only || !payload.allow_policy_gated_writes.value_or(false) ||
                        !input.at("approved").is_boolean() || !input.at("fingerprint").is_string())
                    throw std::runtime_error("Prepared operation review requires current first-party write authority");
                if (!service.review(id, owner, session, input.at("fingerprint").get<std::string>(), input.at("approved").get<bool>(), error))
                    throw std::runtime_error(error);
            } else if (operation == "cancel") {
                if (!service.cancel(id, owner, session, error)) throw std::runtime_error(error);
            } else if (operation != "get") throw std::runtime_error("Unsupported host interaction operation");
            if (!service.get(id, owner, session, snapshot)) throw std::runtime_error("Assignment is unavailable in this session");
        }
        result.ok = true; result.content_json = render(snapshot).dump(); result.content_summary = snapshot.status_message;
        error.clear(); return true;
    } catch (const std::exception & exception) {
        error = exception.what(); result.failure_code = "tool.interaction.control_denied"; result.safe_summary = error; return false;
    }
}
