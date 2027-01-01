#pragma once

#include "plan/plan-types.h"

// Presentation only: a called workflow has its own completion target while
// the durable task continues to own the parent assignment and call stack.
inline common_plan_state common_agent_model_plan_view(
        common_plan_state plan, const common_plan_state * blueprint) {
    if (plan.workflow_call_stack.empty()) return plan;
    if (blueprint) {
        plan.goal = blueprint->goal;
        plan.purpose = blueprint->purpose;
        plan.success_criteria = blueprint->success_criteria;
    } else {
        plan.goal = "Complete the called workflow " +
            (plan.workflow_definition ? plan.workflow_definition->workflow_ref : std::string{});
        plan.purpose = "Return bounded findings to the caller";
        plan.success_criteria = "Report the called workflow's findings and limitations; the caller owns the remaining parent assignment.";
    }
    return plan;
}
