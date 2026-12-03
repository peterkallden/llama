#pragma once
// Native questions are assignment-bound input, never authorization. The runtime
// owns the operation key/checkpoint; model arguments cannot select either.
#include "interaction.h"
#include "agent/tooling/contracts/tool-runtime-contract.h"
common_tool_execution_result common_agent_request_native_interaction(
    const std::shared_ptr<common_agent_interaction_state> &, const std::string & arguments);
