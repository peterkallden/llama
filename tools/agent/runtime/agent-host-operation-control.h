#pragma once
#include "agent-host-operation-service.h"

struct daemon_options;
// Private first-party control adapter. Never register it as a model/App tool.
bool agent_host_operation_control(agent_host_operation_service &, const daemon_options &,
    const common_agent_daemon_tool_payload &, agent_tool_result &, std::string &);
