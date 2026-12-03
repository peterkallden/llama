#pragma once

// Research pauses retain the same outer plan and acquisition workspace. These
// host-only helpers reserve/release plan ownership without completing a step.
#include "continuation-control.h"
struct common_agent_runtime_turn_context;
bool common_agent_pause_research_input(common_agent_runtime_turn_context &,
    common_agent_continuation_budget, size_t reviews = 0, size_t grounding_revisions = 0);
bool common_agent_resolve_research_input(common_agent_runtime_turn_context &);
