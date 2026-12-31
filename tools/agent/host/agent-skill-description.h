#pragma once
#include "agent/agent-bootstrap.h"
#include <functional>

class agent_resource_store;
struct common_agent_generation_request;
struct common_agent_generation_result;

using agent_skill_describer = std::function<bool(common_agent_bootstrap_package &, std::string &)>;
using agent_skill_description_generate = std::function<bool(const common_agent_generation_request &, common_agent_generation_result &, std::string &)>;

// Generate source-backed descriptive steps once, retaining the validated result as an immutable resource.
bool agent_describe_skill_package(common_agent_bootstrap_package & package,
    agent_resource_store & store, const std::string & model_key,
    const agent_skill_description_generate & generate, std::string & error);
