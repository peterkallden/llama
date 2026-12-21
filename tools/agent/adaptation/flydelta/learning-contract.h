#pragma once

#include "tools/agent/runtime/agent-learning-producer.h"
#include <optional>

// Independently grounded by the application before observing model output.
// This is host registration only; no wire/model payload can supply a contract.
struct daemon_flydelta_learning_contract {
    std::string namespace_id;
    std::string session_id;
    std::string turn_id;
    std::string task_key;
    std::string family;
    std::string evidence_ref;
    std::string verifier_json;
    std::string source_class = "unknown";
    std::string producer_split = "unassigned";
};
using daemon_flydelta_learning_contract_provider = std::function<
    std::optional<daemon_flydelta_learning_contract>(const common_agent_request &)>;

// Reuses the native dataset-operation semantic oracle. Unsupported contracts
// remain unknown; tool execution success is necessary but not sufficient.
agent_learning_behavior_verifier daemon_flydelta_contract_verifier(
    daemon_flydelta_learning_contract_provider);
