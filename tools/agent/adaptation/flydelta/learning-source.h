#pragma once

#include "agent/agent-inference.h"
#include "agent/adaptation/flydelta/flydelta-teaching-relation.h"
#include <nlohmann/json.hpp>
#include <map>
class agent_resource_store;
class common_flydelta_teaching_material_runtime;
#include "agent/tooling/schema/tool-output-codec.h"

namespace agent_daemon_flydelta_internal { struct daemon_flydelta_resource_provider; }

// Host-owned exact inputs, after tool presentation and before generation.
// This is not a request to reconstruct prompts from generated answers.
struct daemon_flydelta_learning_context {
    common_agent_generation_request generation;
    common_agent_tool_output_format output_format = common_agent_tool_output_format::native;
    bool presentation_prepared = false;
    std::vector<common_chat_tool> verification_tools;
    bool grounded_answer = false;
};

struct daemon_flydelta_learning_source {
    std::map<std::string, daemon_flydelta_learning_context> contexts;
    nlohmann::ordered_json verifier;
    std::string source_class = "unknown";
    std::string producer_split = "unassigned";
    std::string family;
};

namespace agent_daemon_flydelta_internal {
// Persist full prepared compact-DSL contexts, verifier and linked teaching relation
// through the existing resource store. Host approval/origin are never inferred.
bool daemon_flydelta_persist_learning_source(
    const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
    const common_flydelta_teaching_relation & relation,
    const daemon_flydelta_learning_source & source,
    common_flydelta_teaching_relation & persisted_relation,
    std::string & error);
}

#include "tools/agent/runtime/agent-learning-producer.h"
#include "agent/adaptation/learning-domain-policy.h"
namespace agent_daemon_flydelta_internal {
bool daemon_flydelta_learning_context_json(const daemon_flydelta_learning_context &,
    nlohmann::ordered_json &, std::string &);
agent_learning_producer_factory daemon_flydelta_live_learning_factory(
    agent_resource_store *, agent_learning_behavior_verifier,
    std::shared_ptr<common_flydelta_teaching_material_runtime>, common_learning_domain_policy,
    std::string source_class = "unknown");
}
