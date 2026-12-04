#include "interaction-research.h"
#include "interaction.h"
#include "agent-runtime-context.h"
#include "hash/hash.h"
#include <algorithm>
using json = nlohmann::ordered_json;

bool common_agent_pause_research_input(common_agent_runtime_turn_context & context,
        common_agent_continuation_budget budget, size_t reviews, size_t grounding_revisions) {
    const auto state = context.request.interaction;
    const auto pending = state ? state->pending() : std::nullopt;
    if (!pending || !context.outer_plan || !context.plan_store || !context.error.empty() || !context.result.error.empty()) return false;
    if (context.late_escalation_used && !context.input_checkpoint) {
        state->cancel();
        context.result.error = context.error = "Input after late thinking escalation has no resumable review checkpoint";
        return false;
    }
    std::string task_id;
    if (context.research_workspace) for (const auto & task : context.research_workspace->tasks) {
        if (task.status != common_agent_research_task_status::active) continue;
        if (!task_id.empty()) { context.result.error = context.error = "Research input has multiple active task candidates"; return false; }
        task_id = task.task_id;
    }
    if (task_id.empty()) { context.result.error = context.error = "Research input has no resumable acquisition task"; return false; }
    if (pending->origin != common_agent_interaction_origin::native_question) {
        context.result.error = context.error = "Source-provided research input has no supported acquisition continuation";
        return false;
    }
    auto & plan = *context.outer_plan;
    if (context.request.carried_continuation_budget) {
        const auto & ceiling = *context.request.carried_continuation_budget;
        if (!context.late_escalation_used) budget.executions_remaining = std::min(budget.executions_remaining, ceiling.executions_remaining);
        budget.tool_calls_remaining = std::min(budget.tool_calls_remaining, ceiling.tool_calls_remaining);
        budget.revisions_remaining = std::min(budget.revisions_remaining, ceiling.revisions_remaining);
        budget.new_steps_remaining = std::min(budget.new_steps_remaining, ceiling.new_steps_remaining);
    }
    common_plan_operation waiting;
    waiting.kind = common_plan_operation_kind::record_observation;
    waiting.plan_id = plan.id; waiting.expected_version = plan.version; waiting.host_authorized = true;
    waiting.reason_summary = "reserve research input for the original assignment";
    const auto & key = pending->operation_key;
    waiting.observation = common_plan_observation{"input-phase-wait:" + hash_sha256_hex(key.data(), key.size()), "host_input_wait",
        json{{"turn_id", context.request.turn_id}, {"step_id", "research"}, {"phase", "research"}, {"question_key", key}}.dump(), 1.0f};
    if (!context.plan_store->apply(waiting, plan, context.error)) { context.result.error = context.error; return false; }
    if (const auto previous = state->continuation()) {
        if (previous->plan_id == plan.id && previous->turn_id == context.request.turn_id) {
            reviews = std::max(reviews, previous->reviews_used);
            grounding_revisions = std::max(grounding_revisions, previous->grounding_revisions_used);
        }
    }
    common_agent_interaction_continuation saved{plan.id, context.request.turn_id, plan.version, budget, reviews, grounding_revisions};
    saved.stage = common_agent_interaction_stage::research_phase; saved.question_key = key; saved.research_task_id = task_id;
    if (context.input_checkpoint) saved.runtime = context.input_checkpoint();
    state->checkpoint(std::move(saved));
    context.result.input_required = true;
    context.result.plan_id = plan.id; context.result.plan_version = plan.version;
    context.result.remaining_continuation_budget = budget;
    context.result.response_stop_reason = common_agent_generation_stop_reason::none;
    return true;
}

bool common_agent_resolve_research_input(common_agent_runtime_turn_context & context) {
    const auto state = context.request.interaction;
    const auto saved = state ? state->continuation() : std::nullopt;
    if (!saved || saved->stage != common_agent_interaction_stage::research_phase) return true;
    if (!context.outer_plan || !context.plan_store || !state->responses(saved->question_key)) {
        context.result.error = context.error = "Research continuation has no accepted answer"; return false;
    }
    auto & plan = *context.outer_plan;
    const auto id = "input-phase-resolved:" + hash_sha256_hex(saved->question_key.data(), saved->question_key.size());
    for (const auto & observation : plan.observations) if (observation.id == id) return true;
    common_plan_operation resolved;
    resolved.kind = common_plan_operation_kind::record_observation;
    resolved.plan_id = plan.id; resolved.expected_version = plan.version; resolved.host_authorized = true;
    resolved.reason_summary = "research continued after accepted user input";
    resolved.observation = common_plan_observation{id, "host_input_resolved", json{{"question_key", saved->question_key}}.dump(), 1.0f};
    if (!context.plan_store->apply(resolved, plan, context.error)) { context.result.error = context.error; return false; }
    auto continued = *saved;
    continued.stage = common_agent_interaction_stage::saved_plan;
    continued.plan_version = plan.version;
    state->checkpoint(std::move(continued));
    return true;
}
