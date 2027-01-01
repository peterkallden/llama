#pragma once
#include "../host/agent-skill-description.h"
#include <memory>
struct daemon_options;
class common_agent_runtime_model_residency;
class agent_resource_store;
agent_skill_describer make_agent_template_import_describer(const daemon_options & options,
        std::shared_ptr<common_agent_runtime_model_residency> residency, agent_resource_store & resources);
