#pragma once
#include "agent/skills/skill-bundle.h"
#include "agent/tooling/adapters/adapter-bindings.h"
#include "agent/tooling/catalog/tool-catalog.h"
#include "agent/tooling/registry/tool-registry.h"

const common_agent_skill_bundle * common_resolve_skill_bundle(const common_native_tool_bindings & bindings,
    const nlohmann::ordered_json & arguments, std::string & revision, std::string & error);
bool common_try_register_skill_tool_adapter(const common_tool_definition & definition,
    const common_native_tool_bindings & bindings, common_tool_registry & registry,
    bool & installed, std::string & error);

bool common_try_register_skill_script_adapter(const common_tool_definition & definition,
    const common_native_tool_bindings & bindings, common_tool_registry & registry,
    bool & installed, std::string & error);
