#pragma once

#include "agent/sandbox/sandbox-docker-runtime.h"
#include <memory>
#include <string>
#include <nlohmann/json.hpp>

// Owns bounded DAP sessions. Launches only host-configured argv inside the
// existing container isolation; scope keys are supplied by the host, never tools.
class agent_dap_service {
public:
    agent_dap_service();
    ~agent_dap_service();
    bool start(const std::string & scope, const common_agent_docker_sandbox_config & config,
        const common_agent_sandbox_request & request, const nlohmann::ordered_json & launch,
        nlohmann::ordered_json & output, std::string & error);
    bool command(const std::string & scope, const std::string & method,
        const nlohmann::ordered_json & arguments, nlohmann::ordered_json & output, std::string & error);
private:
    struct impl;
    std::unique_ptr<impl> state;
};

// One host service, in-memory sessions only. Daemon exit closes every session.
std::shared_ptr<agent_dap_service> agent_shared_dap_service();
