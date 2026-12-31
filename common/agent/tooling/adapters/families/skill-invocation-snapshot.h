#pragma once
#include "agent/skills/skill-bundle.h"
#include "agent/tooling/adapters/adapter-bindings.h"

// Prepare an immutable source snapshot, reusing an identical invocation for review retries.
bool common_prepare_skill_invocation_snapshot(const common_native_tool_bindings & bindings,
    const common_agent_skill_bundle & bundle, const nlohmann::ordered_json & invocation,
    const std::vector<agent_resource_descriptor> & inputs, size_t budget,
    agent_resource_descriptor & result, std::string & error);
