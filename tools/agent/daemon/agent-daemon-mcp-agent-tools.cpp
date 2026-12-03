#include "agent-daemon-dispatcher.h"
#include "../runtime/agent-assignment-operation.h"
#include "agent/interaction.h"
#include "agent-daemon-mcp-agent-tools.h"
#include "agent/agent-inbound-contract.h"
#include "../mcp/agent-mcp-task.h"
#include <algorithm>

namespace {
bool read_optional_inbound_limit(
        const agent_mcp_json & arguments,
        const char * name,
        std::optional<int> & value,
        std::string & error) {
    if (!arguments.contains(name)) return true;
    if (!arguments.at(name).is_number_integer()) {
        error = std::string(name) + " must be an integer";
        return false;
    }
    const int parsed = arguments.at(name).get<int>();
    if (parsed < 0) {
        error = std::string(name) + " must be non-negative";
        return false;
    }
    value = parsed;
    return true;
}

bool resolve_inbound_deliberation_policy(
        const common_agent_inbound_request & inbound,
        const daemon_options & options,
        common_agent_deliberation_policy & policy,
        std::string & error) {
    if (!resolve_common_agent_deliberation_policy(
            inbound.thinking_request, policy, error)) {
        return false;
    }

    if (inbound.limits.max_reflection_rounds.has_value()) {
        policy.max_reflection_rounds = *inbound.limits.max_reflection_rounds;
    }
    if (inbound.limits.max_plan_revisions.has_value()) {
        policy.max_plan_revisions = *inbound.limits.max_plan_revisions;
    }
    if (inbound.limits.max_research_iterations.has_value()) {
        policy.max_research_iterations = *inbound.limits.max_research_iterations;
    }
    if (inbound.limits.max_tool_rounds.has_value()) {
        policy.max_tool_rounds = *inbound.limits.max_tool_rounds;
    }

    if (options.max_reflection_rounds > 0 &&
            policy.max_reflection_rounds > options.max_reflection_rounds) {
        error = "inbound max_reflection_rounds exceeds host limit";
        return false;
    }
    if (options.max_plan_revisions > 0 &&
            policy.max_plan_revisions > options.max_plan_revisions) {
        error = "inbound max_plan_revisions exceeds host limit";
        return false;
    }
    if (options.max_research_iterations > 0 &&
            policy.max_research_iterations > options.max_research_iterations) {
        error = "inbound max_research_iterations exceeds host limit";
        return false;
    }
    if (options.max_tool_rounds > 0) {
        if (policy.max_tool_rounds > options.max_tool_rounds) {
            error = "inbound max_tool_rounds exceeds host limit";
            return false;
        }
    }
    error.clear();
    return true;
}
} // namespace

bool prepare_agent_daemon_mcp_command(const daemon_options & options, const agent_mcp_caller_policy & policy,
        const std::string & operation, const agent_mcp_json & arguments,
        agent_daemon_mcp_command & prepared, std::string & callback_error) {
    const std::string input = arguments.value("task", arguments.value("text", std::string()));
    if (input.empty()) {
        callback_error = "agent delegation requires a non-empty task or text";
        return false;
    }

    const auto inbound_id = agent_mcp_new_operation_id();
    common_agent_inbound_request inbound;
    inbound.request_id = "delegation-" + inbound_id;
    inbound.caller_id = policy.caller_id;
    inbound.task = input;
    inbound.namespace_id = policy.namespace_id;
    inbound.project_id = policy.project_id;
    inbound.session_id = policy.caller_id + "-delegated";
    inbound.turn_id = "delegated-" + inbound_id;
    inbound.delegation_depth = arguments.value("delegation_depth", 0);

    const std::string thinking_mode = arguments.value("thinking_mode", "reflective");
    if (!parse_common_agent_thinking_request(thinking_mode, inbound.thinking_request)) {
        callback_error = "unsupported inbound thinking_mode: " + thinking_mode;
        return false;
    }
    if (!read_optional_inbound_limit(
            arguments, "max_reflection_rounds", inbound.limits.max_reflection_rounds, callback_error) ||
            !read_optional_inbound_limit(
            arguments, "max_plan_revisions", inbound.limits.max_plan_revisions, callback_error)) {
        return false;
    }
    if (arguments.contains("max_research_iterations")) {
        if (!arguments["max_research_iterations"].is_number_integer() ||
                arguments["max_research_iterations"].get<int>() < 0) {
            callback_error = "max_research_iterations must be a non-negative integer";
            return false;
        }
        inbound.limits.max_research_iterations =
            static_cast<size_t>(arguments["max_research_iterations"].get<int>());
    }
    if (arguments.contains("max_tool_rounds")) {
        if (!arguments["max_tool_rounds"].is_number_integer() ||
                arguments["max_tool_rounds"].get<int>() < 0) {
            callback_error = "max_tool_rounds must be a non-negative integer";
            return false;
        }
        inbound.limits.max_tool_rounds =
            static_cast<size_t>(arguments["max_tool_rounds"].get<int>());
    }
    if (arguments.contains("resource_refs")) {
        if (!arguments["resource_refs"].is_array()) {
            callback_error = "resource_refs must be an array";
            return false;
        }
        for (const auto & value : arguments["resource_refs"]) {
            if (!value.is_string() || value.get<std::string>().empty()) {
                callback_error = "resource_refs must contain non-empty strings";
                return false;
            }
            common_agent_input_resource input_resource;
            input_resource.resource.uri = value.get<std::string>();
            input_resource.role = "reference";
            inbound.input_resources.push_back(std::move(input_resource));
        }
    }

    common_agent_deliberation_policy inbound_policy;
    if (!resolve_inbound_deliberation_policy(inbound, options, inbound_policy, callback_error)) {
        return false;
    }

    common_agent_daemon_command command;
    command.request_id = inbound.request_id;
    command.type = common_agent_daemon_command_type::run_turn;
    command.turn = common_agent_daemon_turn_payload{};
    // Agent-to-agent callers need a compact handoff summary by default.
    // This remains scoped to the delegated turn; ordinary client turns
    // still opt in through their own include_summary field.
    command.turn->include_summary = true;
    command.turn->request.request_id = command.request_id;
    command.turn->request.turn.mode = common_agent_runtime_host_mode::agent;
    command.turn->request.turn.prompt = operation == "summarize"
        ? "Summarize the following text concisely:\n\n" + input
        : operation == "review_plan"
            ? "Review the following plan for risks, omissions, and next steps:\n\n" + input
            : input;
    command.turn->request.turn.session_id = inbound.session_id;
    command.turn->request.turn.namespace_id = inbound.namespace_id;
    command.turn->request.turn.project_id = inbound.project_id;
    command.turn->request.turn.turn_id = inbound.turn_id;
    command.turn->request.turn.deliberation_policy_override = inbound_policy;
    command.turn->request.turn.input_resources = std::move(inbound.input_resources);
    command.turn->request.turn.allow_policy_gated_writes = policy.allow_writes;
    if (!policy.allowed_tools.empty()) {
        command.turn->request.turn.allowed_exposed_tool_names = policy.allowed_tools;
    }
    command.turn->request.turn.n_predict = static_cast<int>(options.n_predict);
    command.turn->request.turn.execution_control = make_common_agent_runtime_execution_control({
        options.turn_timeout_ms,
        options.inference_step_timeout_ms,
        options.tool_timeout_ms,
        options.mcp_connect_timeout_ms,
        options.mcp_request_timeout_ms,
        options.mcp_shutdown_timeout_ms,
    });
    prepared.command = std::move(command);
    prepared.operation = operation;
    prepared.thinking_mode = common_agent_thinking_mode_name(inbound_policy.mode);
    return true;
}
bool render_agent_daemon_mcp_result(const agent_daemon_mcp_command & prepared,
        const common_agent_daemon_command_result & command_result, agent_mcp_server_tool_result & result,
        std::string & callback_error) {
    const auto & operation = prepared.operation;
    result.ok = command_result.turn_result.ok;
    result.structured_content = {
        {"operation", operation},
        {"request_id", prepared.command.request_id},
        {"operation_id", prepared.command.request_id},
        {"thinking_mode", prepared.thinking_mode},
        {"response", command_result.turn_result.response},
        {"plan_id", command_result.turn_result.plan_id},
        {"event_count", command_result.turn_result.event_count},
        {"trace_count", command_result.turn_result.trace_count},
    };
    if (command_result.turn_result.review_progress)
        result.structured_content["review_progress"] = common_agent_review_progress_json(*command_result.turn_result.review_progress);
    if (command_result.turn_result.unverified_draft)
        result.structured_content["unverified_draft"] = common_agent_unverified_draft_json(*command_result.turn_result.unverified_draft);
    if (command_result.turn_summary.has_value()) {
        const auto & summary = *command_result.turn_summary;
        result.structured_content["turn_summary"] = {
            {"mode", summary.mode},
            {"status", summary.status},
            {"objective", summary.objective},
            {"phases", summary.phases},
            {"tools_used", summary.tools_used},
            {"plan_revisions", summary.plan_revisions},
            {"sources", summary.sources},
            {"evidence_items", summary.evidence_items},
            {"unresolved_items", summary.unresolved_items},
            {"verified", summary.verified},
            {"stop_reason", summary.stop_reason},
            {"unresolved", summary.unresolved},
        };
    }
    const auto failure = command_result.turn_result.error.empty() ? command_result.error : command_result.turn_result.error;
    result.safe_summary = command_result.turn_result.response.empty()
        ? (failure.empty() ? "Agent operation produced no response." : failure) : command_result.turn_result.response;
    result.content = {{{"type", "text"}, {"text", result.safe_summary}}};
    if (!result.ok) {
        result.failure_code = "agent.delegation_failed";
        result.failure_class = command_result.turn_result.failure_class == common_agent_failure_class::timeout
            ? "timeout" : "execution";
        callback_error = failure;
    }
    return result.ok;
}

bool submit_agent_daemon_mcp_task(common_agent_daemon_dispatcher & dispatcher, agent_daemon_mcp_command prepared,
        const agent_mcp_caller_policy & owner, bool supports_input, std::function<bool(std::string &)> admit,
        agent_mcp_task_operation & observed, std::string & error) {
    auto state = std::make_shared<agent_assignment_operation>(prepared.command, owner, supports_input,
        agent_assignment_dispatcher_driver(dispatcher));
    if (!state->start(std::move(admit), error)) return false;
    observed.interaction = state->interaction();
    observed.poll = [state, prepared](bool & ready, agent_mcp_task_completion & completion, std::string & error) {
        common_agent_daemon_completion outcome;
        if (!state->poll(ready, outcome, error) || !ready) return error.empty();
        if (!outcome.infrastructure_error.empty()) {
            completion.protocol_error = {{"code", -32603}, {"message", "Agent executor failed"}}; return true;
        }
        if (outcome.result.turn_result.input_required && state->interaction()->pending()) return true;
        agent_mcp_server_tool_result result;
        render_agent_daemon_mcp_result(prepared, outcome.result, result, error);
        completion.result = agent_mcp_render_tool_call_result(result);
        completion.cancelled = outcome.result.turn_result.cancelled || outcome.result.event == "turn_cancelled";
        return true;
    };
    observed.resume = [state](const agent_mcp_caller_policy & policy, std::string & error) { return state->resume(policy, error); };
    observed.cancel = [state](std::string & error) { return state->cancel(error); };
    return true;
}
