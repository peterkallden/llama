#include "learning-contract.h"
#include "agent/adaptation/flydelta/oracles/dataset-operation.h"
#include <nlohmann/json.hpp>

agent_learning_behavior_verifier daemon_flydelta_contract_verifier(
        daemon_flydelta_learning_contract_provider provider) {
    if (!provider) return {};
    return [provider = std::move(provider)](const common_agent_request & turn,
            const common_agent_generation_request &, const common_agent_generation_result &,
            const common_agent_tool_call & call, const common_tool_execution_result & execution) {
        agent_learning_verification proof;
        if (!execution.ok) return proof;
        const auto bound = provider(turn);
        if (!bound || bound->turn_id.empty() || bound->namespace_id != turn.namespace_id ||
                bound->session_id != turn.session_id || bound->turn_id != turn.turn_id ||
                bound->task_key.empty() || bound->family.empty() || bound->evidence_ref.empty() ||
                bound->verifier_json.empty() || bound->verifier_json.size() > 1024U*1024U) return proof;
        using json = nlohmann::ordered_json;
        const auto spec = json::parse(bound->verifier_json, nullptr, false);
        if (!spec.is_object() || spec.value("semantic_kind", "") != "dataset_operation" ||
                spec.value("oracle_ref", "") != "flydelta://oracle/dataset-operation" ||
                spec.value("oracle_revision", "") != "v1" ||
                spec.value("oracle_policy_revision", "") != "v1" ||
                !spec.contains("expected_decision")) return proof;
        common_flydelta_oracle_request request;
        request.semantic_kind = "dataset_operation";
        request.oracle_ref = "flydelta://oracle/dataset-operation";
        request.oracle_revision = "v1";
        request.policy_revision = "v1";
        common_flydelta_semantic_decision_status status;
        std::string error;
        if (!common_flydelta_parse_semantic_decision(spec.at("expected_decision").dump(),
                request.expected_decision, status, error)) return proof;
        request.expected_decision_available = true;
        const auto arguments = json::parse(call.arguments_json, nullptr, false);
        if (!arguments.is_object()) return proof;
        common_flydelta_oracle_result result;
        if (!common_flydelta_dataset_operation_oracle(request,
                json{{"name", call.name}, {"arguments", arguments}}.dump(), result, error) ||
                !error.empty() || !result.known) return proof;
        proof.host_verified = true;
        proof.passed = result.verdict == common_flydelta_oracle_verdict::satisfied;
        proof.verifier_json = bound->verifier_json;
        proof.evidence_ref = bound->evidence_ref;
        proof.task_key = bound->task_key;
        proof.family = bound->family;
        proof.source_class = bound->source_class;
        proof.producer_split = bound->producer_split;
        return proof;
    };
}
