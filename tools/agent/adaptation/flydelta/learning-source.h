#pragma once

#include "agent/agent-inference.h"
#include "agent/adaptation/flydelta/flydelta-teaching-relation.h"
#include <nlohmann/json.hpp>
#include <map>
#include "agent/tooling/schema/tool-output-codec.h"

namespace agent_daemon_flydelta_internal { struct daemon_flydelta_resource_provider; }

// Host-owned exact inputs, after tool presentation and before generation.
// This is not a request to reconstruct prompts from generated answers.
struct daemon_flydelta_learning_context {
    common_agent_generation_request generation;
    common_agent_tool_output_format output_format = common_agent_tool_output_format::native;
    bool presentation_prepared = false;
    std::vector<common_chat_tool> verification_tools;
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
