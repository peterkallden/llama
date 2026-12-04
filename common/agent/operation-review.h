#pragma once

// Review one concrete, host-prepared side effect. Existing capability/write
// policy remains the ceiling. This contract does not execute or persist work.
#include <nlohmann/json.hpp>
#include <memory>
#include <map>
#include <functional>
#include <string>

class common_agent_interaction_state;
enum class common_agent_operation_review_mode { allow, ask, deny };
enum class common_agent_operation_review_status { permitted, waiting, denied };
struct common_agent_prepared_operation {
    std::string tool_name;
    // Canonical source/content/policy/command identity; never model review data.
    nlohmann::ordered_json identity;
    // Bounded safe display material. Do not include credential values.
    nlohmann::ordered_json presentation;
};
struct common_agent_operation_review_result {
    common_agent_operation_review_status status = common_agent_operation_review_status::denied;
    std::string fingerprint;
    std::string message;
    bool user_approved = false;
    std::function<bool()> dispatch;
};
common_agent_operation_review_result common_agent_review_operation(
    const std::shared_ptr<common_agent_interaction_state> &, common_agent_operation_review_mode,
    const common_agent_prepared_operation &);

inline common_agent_operation_review_mode common_agent_operation_review_policy(
        const std::map<std::string, std::string> & policy, const std::string & tool) {
    const auto found = policy.find(tool);
    if (found == policy.end() || found->second == "allow") return common_agent_operation_review_mode::allow;
    if (found->second == "ask") return common_agent_operation_review_mode::ask;
    return common_agent_operation_review_mode::deny;
}
