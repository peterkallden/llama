#pragma once
#include "agent-assignment-operation.h"
#include "agent-operation-store.h"

// Transport rendering is the only variable part of assignment observation.
using agent_assignment_result_renderer = std::function<void(const common_agent_daemon_completion &,
    agent_operation_completion &, std::string &)>;
bool agent_assignment_observe(common_agent_daemon_command, const agent_caller_policy &, bool supports_input,
    agent_assignment_driver, agent_operation_store::admission, agent_assignment_result_renderer,
    agent_operation_observer &, std::string &,
    common_agent_interaction_host_surface = common_agent_interaction_host_surface::ordinary);
