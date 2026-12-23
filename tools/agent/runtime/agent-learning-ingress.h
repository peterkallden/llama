#pragma once
#include "agent-learning-producer.h"
struct common_learning_domain_policy;

// Policy-bound production entry. The compatibility overload is available for
// unconfigured/model-free callers; daemon collection always supplies policy.
std::shared_ptr<agent_learning_producer> make_agent_learning_ingress(
    agent_resource_store *, const common_agent_request &, std::shared_ptr<agent_learning_producer>,
    const common_learning_domain_policy &, std::string source_class);

// Persist a boundary/failure checkpoint without re-running teaching admission.
void agent_observe_learning_checkpoint(const std::shared_ptr<agent_learning_producer> &,
    const common_plan_state &, const common_agent_result *) noexcept;
