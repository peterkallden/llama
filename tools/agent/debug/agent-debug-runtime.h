#pragma once
#include "agent/sandbox/sandbox-host-config.h"
#include "agent-dap-session.h"

// Adapter from the existing reviewed sandbox request to a persistent DAP run.
std::shared_ptr<common_agent_sandbox_runtime> agent_make_debug_runtime(
    const common_agent_sandbox_host_config & config, const std::string & scope,
    common_agent_sandbox_request & request, std::string & error);
