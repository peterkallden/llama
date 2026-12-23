#pragma once
#include "agent-learning-producer.h"
#include "agent-runtime-assembly.h"
#include <optional>

// Host-owned post-turn admission; never performs training or changes activation.
std::optional<bool> agent_resume_learning_review(const common_agent_request &,
    common_agent_result &, std::string &);
bool agent_review_learning(common_agent_inference &, const common_agent_request &,
    const common_agent_runtime_config &, const std::shared_ptr<agent_learning_producer> &,
    common_agent_result &, bool outcome, std::string &);
