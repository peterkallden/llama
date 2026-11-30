#pragma once

// Project-scoped source authority. Proposals grant no access. Only the host's
// authenticated approval endpoint can activate a concrete proposal revision.
// Records live in the resource store under a host-only namespace; never expose
// that namespace through model-controlled resource operations.
#include "resource/resource-contract.h"
#include "agent/agent-scope.h"
#include <nlohmann/json.hpp>
#include <functional>
#include <mutex>
#include <string>

using agent_project_source_json = nlohmann::ordered_json;

class agent_project_sources {
public:
    static agent_project_sources & instance();
    // All operations are serialized with persistence. The host endpoint must
    // supply approval authority separately from model tool arguments.
    agent_project_source_json execute(agent_resource_store & store, const common_agent_scope & scope,
        const agent_project_source_json & request, bool approval_authority);
    agent_project_source_json resolve(agent_resource_store & store, const common_agent_scope & scope,
        const std::string & source_id, const std::string & profile);
private:
    std::mutex mutex_;
};
