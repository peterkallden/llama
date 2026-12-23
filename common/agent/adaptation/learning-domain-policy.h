#pragma once

#include "agent/contracts/agent-request.h"
#include "agent/contracts/agent-result.h"
#include "plan/plan-types.h"

#include <map>
#include <string>

// One policy covers all tool transports. A family override narrows or
// enables tool-use collection for a canonical family such as diagnostics,
// independent of whether the tool was native, MCP, or OpenAPI backed.
struct common_learning_domain_policy {
    bool configured = false;
    bool planning = false;
    bool tool_use = false;
    bool research = false;
    bool procedure_learning = false;
    std::map<std::string, bool> tool_use_families;
};

bool common_learning_domain_policy_allows(
        const common_learning_domain_policy & policy,
        const common_agent_request & request,
        const common_plan_state & plan,
        const common_agent_result & result);

// Training permission is independent of collection, model assessment and activation.
struct common_learning_review_thresholds {
    float min_confidence = 0.75f;
    float min_reuse = 0.65f;
};
struct common_learning_review_policy {
    std::string mode = "collect_only";
    std::string partition = "train";
    common_learning_review_thresholds thresholds;
    std::map<std::string, common_learning_review_thresholds> stages;
    size_t max_candidates = 4;
    size_t max_context_chars = 16384;
    int n_predict = 384;
};
nlohmann::ordered_json common_learning_review_policy_json(const common_learning_review_policy &);
bool common_learning_review_policy_parse(const nlohmann::ordered_json &, common_learning_review_policy &, std::string &);
