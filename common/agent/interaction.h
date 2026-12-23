#pragma once

#include <nlohmann/json.hpp>
#include "agent/continuation-control.h"
#include <cstdint>
#include <map>
#include <memory>
#include <vector>
#include <mutex>
#include <optional>
#include <string>

// Only a trusted host control adapter may select first_party_user. This is not
// a wire field and never comes from model or form content.
enum class common_agent_interaction_reply_authority { client, first_party_user };
enum class common_agent_interaction_host_surface { ordinary, trusted_review };

enum class common_agent_interaction_origin { external, native_question, policy_approval };
inline const char * common_agent_interaction_origin_name(common_agent_interaction_origin value) {
    switch (value) {
        case common_agent_interaction_origin::external: return "external";
        case common_agent_interaction_origin::native_question: return "native_question";
        case common_agent_interaction_origin::policy_approval: return "policy_approval";
    }
    return "external";
}

// One accepted assignment owns this state. Protocol adapters project it; model
// output and client requestState never grant execution or filesystem authority.
struct common_agent_pending_interaction {
    std::string operation_key;
    nlohmann::ordered_json requests;
    std::string request_state;
    std::string remote_task_id;
    uint64_t revision = 0;
    common_agent_interaction_origin origin = common_agent_interaction_origin::external;
};

enum class common_agent_interaction_stage { saved_plan, route_selection, research_phase, learning_review };

struct common_agent_interaction_runtime_checkpoint;
struct common_agent_interaction_continuation {
    std::string plan_id;
    std::string turn_id;
    uint64_t plan_version = 0;
    common_agent_continuation_budget budget;
    size_t reviews_used = 0;
    size_t grounding_revisions_used = 0;
    common_agent_interaction_stage stage = common_agent_interaction_stage::saved_plan;
    std::string stage_prompt;
    std::string question_key;
    std::string research_task_id;
    std::shared_ptr<const common_agent_interaction_runtime_checkpoint> runtime;
};
class common_agent_interaction_state {
public:
    using json = nlohmann::ordered_json;
    explicit common_agent_interaction_state(common_agent_interaction_host_surface surface = common_agent_interaction_host_surface::ordinary)
        : host_surface_(surface) {}
    bool supports_host_review() const { return host_surface_ == common_agent_interaction_host_surface::trusted_review; }
    bool require(const std::string & operation_key, const json & requests,
        const std::string & request_state, const std::string & remote_task_id, std::string & error,
        common_agent_interaction_origin origin = common_agent_interaction_origin::external);
    std::optional<common_agent_pending_interaction> pending() const;
    // Validation is side-effect free. The durable owner records acceptance
    // before apply is called and before execution can be rescheduled.
    bool validate(const json & responses, json & accepted, std::string & error,
        common_agent_interaction_reply_authority = common_agent_interaction_reply_authority::client) const;
    bool apply(uint64_t expected_revision, const json & accepted, std::string & error,
        common_agent_interaction_reply_authority = common_agent_interaction_reply_authority::client);
    std::optional<common_agent_interaction_reply_authority> response_authority(const std::string & operation_key) const;
    std::optional<json> responses(const std::string & operation_key) const;
    std::optional<common_agent_pending_interaction> request(const std::string & operation_key) const;
    bool ready() const;
    // Claim a host-approved fingerprint once before a concrete side effect.
    bool claim_approval(const std::string & operation_key, const std::string & fingerprint, std::string & error);
    // Final cancellation check and single dispatch of an already claimed grant.
    bool commit_approval(const std::string & operation_key, const std::string & fingerprint);
    // Read projection of accepted native questions only; excludes external forms and approvals.
    json native_answers() const;
    void cancel();
    void release_resources();
    void bind_operation(std::string);
    std::string operation() const;
    void retain(const std::string &, std::shared_ptr<void>);
    std::shared_ptr<void> retained(const std::string &) const;
    bool keep_alive(const std::vector<std::shared_ptr<void>> &);
    void checkpoint(common_agent_interaction_continuation continuation);
    std::optional<common_agent_interaction_continuation> continuation() const;
private:
    struct entry {
        common_agent_pending_interaction request;
        json responses = json::object();
        bool approval_claimed = false;
        bool approval_dispatched = false;
        common_agent_interaction_reply_authority authority = common_agent_interaction_reply_authority::client;
    };
    bool validate_locked(const json &, json &, std::string &, common_agent_interaction_reply_authority) const;
    const common_agent_interaction_host_surface host_surface_;
    mutable std::mutex mutex_;
    std::map<std::string, entry> entries_;
    std::string active_key_;
    std::string operation_;
    uint64_t revision_ = 0;
    bool cancelled_ = false;
    std::optional<common_agent_interaction_continuation> continuation_;
    std::map<std::string, std::shared_ptr<void>> retained_;
    std::vector<std::shared_ptr<void>> keep_alive_;
};

// Unfinished input-bound steps are not candidates for unrelated assignments.
// The reservation is an ordinary host-authored plan observation, not a store.
std::optional<std::string> common_agent_input_plan_wait_turn(const common_plan_state &);
