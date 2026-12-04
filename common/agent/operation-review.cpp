#include "operation-review.h"
#include "interaction.h"
#include "hash/hash.h"

common_agent_operation_review_result common_agent_review_operation(
        const std::shared_ptr<common_agent_interaction_state> & state, common_agent_operation_review_mode mode,
        const common_agent_prepared_operation & operation) {
    using json = nlohmann::ordered_json;
    common_agent_operation_review_result result;
    if (mode == common_agent_operation_review_mode::deny) { result.message = "Host policy denies this operation"; return result; }
    if (mode == common_agent_operation_review_mode::allow) {
        if (state && !state->operation().empty() && state->request(state->operation() + ":review")) {
            result.message = "Review policy changed for an already prepared operation"; return result;
        }
        result.status = common_agent_operation_review_status::permitted; return result;
    }
    if (!state || !state->supports_host_review() || state->operation().empty()) {
        result.message = "Operation review requires a resumable first-party host assignment"; return result;
    }
    if (operation.tool_name.empty() || !operation.identity.is_object() || !operation.presentation.is_object() || operation.presentation.empty() ||
            operation.identity.dump().size() > 65536 || operation.presentation.dump().size() > 24576) {
        result.message = "Prepared operation exceeds the review contract"; return result;
    }
    const auto canonical = nlohmann::json::parse(json{{"tool", operation.tool_name}, {"identity", operation.identity},
        {"presentation", operation.presentation}}.dump()).dump();
    result.fingerprint = "sha256:" + hash_sha256_hex(canonical.data(), canonical.size());
    const auto key = state->operation() + ":review";
    const auto request_key = key + ":" + result.fingerprint;
    const auto id = "review:" + hash_sha256_hex(request_key.data(), request_key.size()).substr(0, 32);
    const json requests = {{id, {{"method", "elicitation/create"}, {"params", {{"mode", "form"},
        {"message", "Review this prepared operation before it executes."},
        {"requestedSchema", {{"type", "object"}, {"properties", {{"confirm", {{"type", "boolean"}}}}}, {"required", {"confirm"}}}},
        {"_meta", {{"io.llama-agent/interaction", {{"kind", "approval"}, {"title", "Review " + operation.tool_name},
            {"fingerprint", result.fingerprint}, {"operation", operation.presentation}}}}}}}}}};
    if (!state->require(key, requests, result.fingerprint, {}, result.message, common_agent_interaction_origin::policy_approval)) return result;
    const auto responses = state->responses(key);
    if (!responses) { result.status = common_agent_operation_review_status::waiting; result.message = "Waiting for operation review"; return result; }
    const auto & reply = responses->at(id);
    if (reply.value("action", std::string()) != "accept" || !reply.value("content", json::object()).value("confirm", false)) {
        result.message = "Prepared operation was not approved"; return result;
    }
    if (!state->claim_approval(key, result.fingerprint, result.message)) return result;
    result.status = common_agent_operation_review_status::permitted; result.user_approved = true;
    result.dispatch = [weak = std::weak_ptr<common_agent_interaction_state>(state), key, fingerprint = result.fingerprint] {
        const auto owner = weak.lock(); return owner && owner->commit_approval(key, fingerprint);
    };
    result.message.clear(); return result;
}
