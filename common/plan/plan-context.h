#pragma once
#include "plan/plan-types.h"
#include <nlohmann/json_fwd.hpp>
struct common_plan_context_config {
    size_t char_budget = 2048;
    // Full runtime renderers retain raw observations for host diagnostics.
    // Model-facing renderers normally carry the bounded verified projection
    // separately, so they can disable this section and avoid duplication.
    bool include_observations = true;
};
// Match the complete host-generated identity; step IDs may contain colons.
const common_plan_step * common_plan_find_tool_observation_step(
    const common_plan_state & plan, const common_plan_observation & observation);
std::string common_plan_escape_context_text(const std::string & text);
std::string common_plan_render_context(const common_plan_state & plan, const common_plan_context_config & config = {});
std::string common_plan_render_tool_observations(
        const common_plan_state & plan,
        const common_plan_context_config & config = {});
std::string common_plan_render_step_context(const common_plan_state & plan, const common_plan_step & step, const common_plan_context_config & config = {});

// Retain the complete original method outline as provenance, never evidence.
// Shared current task outline and retained decisions, including legacy journals.
nlohmann::ordered_json common_plan_method_outline(const common_plan_state & plan);
nlohmann::ordered_json common_plan_method_progress(const common_plan_state & plan);

common_plan_observation common_plan_make_blueprint_outline(
    const common_plan_state & blueprint, const std::string & instance_id);

// Bounded read-only projection of the canonical bound plan. Paging is tied to
// the caller-observed plan version by plan.get, never to a copied context store.
bool common_plan_read_projection(const common_plan_state & plan, size_t budget_chars,
    size_t step_offset, size_t observation_offset, nlohmann::ordered_json & output, std::string & error);

// Retained model work products, explicitly separate from verified tool evidence.
// Only completed reasoning steps qualify; omissions are disclosed.
std::string common_plan_render_reasoning_observations(
    const common_plan_state & plan, size_t char_budget = 8192);

// Recorded verification outcomes are evidence of checks at their execution time.
std::string common_plan_render_workflow_verifications(const common_plan_state & plan, size_t char_budget = 2048);
