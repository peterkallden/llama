#include "interaction-runtime.h"
#include "interaction.h"
#include "agent-runtime-context.h"
#include "contracts/agent-result.h"
#include "runtime/agent-tool-runtime.h"
#include <algorithm>

bool common_agent_restore_input_runtime(common_agent_request & request,
        common_agent_result & result, const common_agent_tool_runtime * tools,
        const std::shared_ptr<const common_agent_interaction_runtime_checkpoint> & input_frame) {
    const auto input_continuation = request.interaction ? request.interaction->continuation() : std::nullopt;
    if (input_frame && (!input_continuation || input_continuation->runtime != input_frame)) {
        result.error = "Runtime input checkpoint has no continuation owner"; return false;
    }
    if (input_frame) {
        if (!request.interaction->ready() || !request.plan_id || *request.plan_id != input_continuation->plan_id ||
                input_continuation->turn_id != request.turn_id ||
                input_frame->namespace_id != request.namespace_id || input_frame->project_id != request.project_id ||
                input_frame->session_id != request.session_id) {
            result.error = "Runtime input checkpoint does not match this assignment"; return false;
        }
        request.deliberation_policy = input_frame->policy;
        request.cognitive_state = input_frame->cognitive_state;
        request.max_reflection_rounds = input_frame->max_reflection_rounds;
        request.prompt = input_frame->prompt;
        request.reflection_followup_context = input_frame->reflection_followup_context;
        request.synthesis_state = input_frame->synthesis_state;
        auto budget = input_continuation->budget;
        if (request.carried_continuation_budget) {
            const auto & ceiling = *request.carried_continuation_budget;
            budget.executions_remaining = std::min(budget.executions_remaining, ceiling.executions_remaining);
            budget.tool_calls_remaining = std::min(budget.tool_calls_remaining, ceiling.tool_calls_remaining);
            budget.revisions_remaining = std::min(budget.revisions_remaining, ceiling.revisions_remaining);
            budget.new_steps_remaining = std::min(budget.new_steps_remaining, ceiling.new_steps_remaining);
        }
        request.carried_continuation_budget = budget;
        request.max_iterations = budget.executions_remaining;
        request.max_tool_batches = std::min(request.max_tool_batches, budget.tool_calls_remaining);
        result.research_result = input_frame->research_result;
        result.revised = input_frame->late_escalation_used;
        if (input_frame->late_escalation_used && tools && tools->has_execution_envelope() && !tools->set_execution_phase(
                request.deliberation_policy.mode == common_agent_thinking_mode::research
                    ? common_agent_execution_phase::research : common_agent_execution_phase::deliberate)) {
            result.error = "Runtime input checkpoint is outside the current execution envelope"; return false;
        }
    }
    return true;
}

void common_agent_capture_input_values(common_agent_interaction_runtime_checkpoint & frame,
        const common_agent_runtime_turn_context & turn) {
    const auto & request = turn.request;
    frame.namespace_id = request.namespace_id; frame.project_id = request.project_id; frame.session_id = request.session_id;
    frame.policy = request.deliberation_policy; frame.cognitive_state = request.cognitive_state;
    frame.max_reflection_rounds = request.max_reflection_rounds;
    frame.late_escalation_used = turn.late_escalation_used; frame.research_reopened = turn.research_reopened;
    frame.research_completed = turn.result.research_result.has_value() && turn.research_workspace &&
        std::none_of(turn.research_workspace->tasks.begin(), turn.research_workspace->tasks.end(),
            [](const auto & task) { return task.status == common_agent_research_task_status::active; });
    frame.prompt = request.prompt; frame.reflection_followup_context = request.reflection_followup_context;
    frame.research_synthesis_context = turn.research_synthesis_context;
    frame.synthesis_state = request.synthesis_state; frame.research_result = turn.result.research_result;
}
