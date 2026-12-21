#pragma once

#include "agent/agent-inference.h"
#include "agent/contracts/agent-request.h"
#include "agent/tooling/contracts/tool-runtime-contract.h"
#include "agent/tooling/schema/tool-output-codec.h"
#include <functional>
#include <memory>

struct common_agent_result;

// Request-owned observation only. No acceptance, steering or weight updates.
class agent_learning_producer {
public:
    virtual ~agent_learning_producer() = default;
    virtual void generation(const common_agent_generation_request &,
        const common_agent_generation_result &, const std::vector<common_chat_tool> &,
        common_agent_tool_output_format) = 0;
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
