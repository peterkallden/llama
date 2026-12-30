#include "agent-daemon-mcp-agent-tools.h"

#include "../mcp/agent-mcp-task.h"
#include "../runtime/agent-assignment-observer.h"
#include "agent-daemon-dispatcher.h"
#include "agent/contracts/agent-inbound-contract.h"
#include "agent/interaction.h"
#include "plan/plan-context.h"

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

bool prepare_agent_daemon_mcp_command(const daemon_options &                         options,
                                      const agent_mcp_caller_policy &                policy,
                                      const std::string &                            operation,
                                      const agent_mcp_json &                         arguments,
                                      agent_daemon_mcp_command &                     prepared,
                                      std::string &                                  callback_error,
                                      const common_agent_template_library_snapshot * libraries) {
    const std::string input = arguments.value("task", arguments.value("text", std::string()));
    if (input.empty()) {
        callback_error = "agent delegation requires a non-empty task or text";
        return false;
    }

    std::optional<std::string> blueprint;
    if (arguments.contains("blueprint_ref")) {
        if (!arguments["blueprint_ref"].is_string() ||
            arguments["blueprint_ref"].get_ref<const std::string &>().empty() ||
            arguments["blueprint_ref"].get_ref<const std::string &>().size() > 512 || !libraries) {
            callback_error = "blueprint_ref requires an authorized installed method";
            return false;
        }
        const auto requested = arguments["blueprint_ref"].get<std::string>();
        for (const auto & library : libraries->revisions) {
            if (!library.current ||
                !common_agent_template_library_available(library, policy.namespace_id, policy.project_id)) {
                continue;
            }
            for (const auto & item : library.blueprints) {
                if (requested != library.library_id + ":" + item.first) {
                    continue;
                }
                const auto found = libraries->definitions.find(item.second);
                if (found != libraries->definitions.end() && found->second.kind == common_plan_kind::blueprint) {
                    blueprint = requested;
                }
            }
        }
        if (!blueprint) {
            callback_error = "blueprint_ref is unavailable in the caller's method library";
            return false;
        }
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
    command.turn->request.turn.blueprint_ref                = blueprint;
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

bool render_agent_daemon_mcp_result(const agent_daemon_mcp_command &           prepared,
                                    const common_agent_daemon_command_result & command_result,
                                    agent_mcp_server_tool_result &             result,
                                    std::string &                              callback_error,
                                    common_plan_store *                        plans) {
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
    if (plans && !command_result.turn_result.plan_id.empty() && prepared.command.turn) {
        const auto & owner = prepared.command.turn->request.turn;
        std::string  error;
        const auto   plan = plans->get(command_result.turn_result.plan_id, error);
        if (error.empty() && plan && plan->namespace_id == owner.namespace_id && plan->project_id == owner.project_id &&
            plan->session_id == owner.session_id && plan->turn_id == owner.turn_id) {
            if (plan->route_binding) {
                const auto & route                  = *plan->route_binding;
                result.structured_content["method"] = {
                    { "blueprint_ref",      route.blueprint_ref      },
                    { "blueprint_revision", route.blueprint_revision },
                    { "workflow_ref",       route.workflow_ref       },
                    { "workflow_revision",  route.workflow_revision  }
                };
                if (owner.blueprint_ref) {
                    result.structured_content["method"]["requested_blueprint_ref"] = *owner.blueprint_ref;
                }
            }
            agent_mcp_json projection;
            if (common_plan_read_projection(*plan, 6000, 0, 0, projection, error)) {
                result.structured_content["plan"] = std::move(projection);
            } else {
                result.structured_content["plan_unavailable"] = "Plan projection exceeds the bounded result budget.";
            }
        } else {
            result.structured_content["plan_unavailable"] = "Plan is unavailable in this assignment scope.";
        }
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

bool submit_agent_daemon_mcp_task(common_agent_daemon_dispatcher &   dispatcher,
                                  agent_daemon_mcp_command           prepared,
                                  const agent_mcp_caller_policy &    owner,
                                  bool                               supports_input,
                                  std::function<bool(std::string &)> admit,
                                  agent_mcp_task_operation &         observed,
                                  std::string &                      error,
                                  common_plan_store *                plans) {
    return agent_assignment_observe(
        prepared.command, owner, supports_input, agent_assignment_dispatcher_driver(dispatcher), std::move(admit),
        [prepared, plans](const common_agent_daemon_completion & outcome, auto & completion, std::string & e) {
            agent_mcp_server_tool_result result;
            render_agent_daemon_mcp_result(prepared, outcome.result, result, e, plans);
            completion.result = agent_mcp_render_tool_call_result(result);
        },
        observed, error);
}
