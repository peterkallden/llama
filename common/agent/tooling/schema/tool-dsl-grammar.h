#pragma once

#include "chat.h"
#include "plan/plan-model-limits.h"
#include <cstddef>
#include <string>
#include <vector>

enum class common_tool_dsl_grammar_form { action, plan, arguments, reflection_arguments };

// Sampling-time projection of authorized input schemas. Restricts tool/field
// names, scalar types/cardinality, required fields and bounded plan structure.
// Fields are generated in schema order; the codec remains order independent.
// Host validators still own semantic constraints, bindings, authorization,
// array index consistency, directive contents and execution semantics.
// Arguments forms require exactly one selected tool. Reflection arguments add
// the host repair decision prefix before the same projected argument fields. Empty/invalid catalogs
// return an error instead of silently requesting unconstrained generation, except
// for an explicitly enabled reasoning-only plan.
std::string common_build_tool_dsl_grammar(
    const std::vector<common_chat_tool> & tools,
    common_tool_dsl_grammar_form form,
    std::string & error,
    size_t max_steps = 5,
    size_t max_goal_chars = common_plan_model_goal_max_chars,
    const std::vector<std::string> & repair_handles = {},
    bool allow_reasoning = false);
