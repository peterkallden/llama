#pragma once

#include "agent/agent-inference.h"
#include "agent/contracts/agent-request.h"
#include "agent/tooling/contracts/tool-runtime-contract.h"
#include "agent/tooling/schema/tool-output-codec.h"
#include <functional>
#include <memory>

struct common_agent_result;

struct agent_learning_decision_observation {
    uint64_t sequence = 0;
    std::string actor = "model";
    std::string stage;
};

struct agent_learning_ingress_status {
    size_t observed = 0, pending = 0, duplicate = 0, dropped = 0, errors = 0, bytes = 0;
};

// Request-owned observation only. No acceptance, steering or weight updates.
class agent_learning_producer {
public:
    virtual ~agent_learning_producer() = default;
    virtual void decision(const common_agent_generation_request &, const common_agent_generation_result &,
        const agent_learning_decision_observation &) {}
    virtual agent_learning_ingress_status ingress_status() const { return {}; }
    virtual nlohmann::ordered_json review_candidates() const { return nlohmann::ordered_json::array(); }
    virtual bool record_admission(const nlohmann::ordered_json &) { return false; }
    virtual void generation(const common_agent_generation_request &,
        const common_agent_generation_result &, const std::vector<common_chat_tool> &,
        common_agent_tool_output_format) = 0;
    // Actual host binding between the emitted decision and authorized execution.
    // Carries provenance only; it never changes the model output or tool call.
    virtual void bound_call(const common_agent_tool_call &, const common_agent_tool_call &) {}
    virtual void execution(const common_agent_tool_call &, const common_tool_execution_result &) = 0;
    virtual void answer_generation(const common_agent_generation_request &,
        const common_agent_generation_result &,const nlohmann::ordered_json &) {}
    virtual void completed(const common_plan_state &,const common_agent_result * = nullptr) {}
};

struct common_agent_runtime_tooling;
using agent_learning_producer_factory = std::function<std::shared_ptr<agent_learning_producer>(const common_agent_request &, const common_agent_runtime_tooling &)>;

// All observation failures are auxiliary: never regenerate, mutate or fail the turn.
common_agent_generation_result agent_generate_observed(common_agent_inference &,
    const common_agent_generation_request &, const std::vector<common_chat_tool> &,
    common_agent_tool_output_format, const std::shared_ptr<agent_learning_producer> &);
void agent_observe_tool_binding(const std::shared_ptr<agent_learning_producer> &,
    const common_agent_tool_call & model_call, const common_agent_tool_call & execution_call) noexcept;
void agent_observe_tool_execution(const std::shared_ptr<agent_learning_producer> &,
    const common_agent_tool_call &, const common_tool_execution_result &) noexcept;

// Supplied only by a registered host verifier, never parsed from model/tool text.
struct agent_learning_verification {
    bool host_verified = false;
    bool passed = false;
    std::string verifier_json;
    std::string evidence_ref;
    std::string task_key;
    std::string family;
    std::string source_class = "unknown";
    std::string producer_split = "unassigned";
};
using agent_learning_behavior_verifier = std::function<agent_learning_verification(
    const common_agent_request &, const common_agent_generation_request &,
    const common_agent_generation_result &, const common_agent_tool_call &,
    const common_tool_execution_result &)>;

// Decorate the request's inference once. This observes all generation purposes,
// including tool-free reflection/research, without repeating model execution.
std::unique_ptr<common_agent_inference> make_agent_observed_inference(
    common_agent_inference &, std::shared_ptr<agent_learning_producer>);

class agent_resource_store;
// Generic persistence facade over the existing specialized teaching producer.
std::shared_ptr<agent_learning_producer> make_agent_learning_ingress(
    agent_resource_store *, const common_agent_request &, std::shared_ptr<agent_learning_producer>,
    std::string source_class = "unknown");
