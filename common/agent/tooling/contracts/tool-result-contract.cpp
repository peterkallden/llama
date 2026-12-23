#include "agent/tooling/contracts/tool-result-contract.h"

#include "memory/memory-types.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <utility>

using json = nlohmann::ordered_json;

namespace {

json common_tool_memory_hit_to_json(const common_memory_hit & hit) {
    json result = {
        {"memory", common_tool_memory_record_to_json(hit.memory)},
        {"score", hit.final_score}, {"provenance", hit.provenance}};
    if (!hit.match_basis.empty()) {
        result["match"] = {{"basis", hit.match_basis}, {"direct_score", hit.semantic_score}, {"graph_score", hit.graph_score},
            {"recency_score", hit.recency_score}, {"terms", hit.matched_terms}, {"relations", json::array()}, {"establishes_truth", false}};
        for (const auto & edge : hit.matched_relations) result["match"]["relations"].push_back({
            {"from", edge.from}, {"relation", edge.relation}, {"to", edge.to}, {"weight", edge.weight}, {"created_at", edge.created_at}});
    }
    return result;
}

} // namespace

json common_tool_memory_record_to_json(
        const common_memory_record & memory) {
    return {
        {"id", memory.id},
        {"kind", common_memory_kind_name(memory.kind)},
        {"content", memory.content},
        {"summary", memory.summary},
        {"scope", common_memory_scope_name(memory.scope)},
        {"importance", memory.importance},
        {"confidence", memory.confidence},
        {"created_at", memory.created_at},
    };
}

json common_tool_memory_search_result_to_json(
        const common_tool_memory_search_payload & result) {
    json values = json::array();
    for (const auto & hit : result.hits) {
        values.push_back(common_tool_memory_hit_to_json(hit));
    }
    return {
        {"results", std::move(values)},
    };
}

json common_tool_memory_get_result_to_json(
        const common_memory_record & memory) {
    return {
        {"memory", common_tool_memory_record_to_json(memory)},
    };
}

json common_tool_memory_remember_result_to_json(
        const common_tool_memory_remember_payload & result) {
    json payload = {
        {"ok", result.ok},
        {"decision", result.decision},
        {"reason", result.reason},
        {"kind", common_memory_kind_name(result.kind)},
        {"scope", common_memory_scope_name(result.scope)},
        {"content", result.content},
        {"related_count", result.related_count},
    };
    if (!result.related.empty()) {
        json related = json::array();
        for (const auto & hit : result.related) {
            related.push_back({
                {"id", hit.id},
                {"kind", common_memory_kind_name(hit.kind)},
                {"score", hit.score},
                {"content", hit.content},
            });
        }
        payload["related"] = std::move(related);
    }
    if (result.id.has_value()) {
        payload["id"] = *result.id;
    }
    if (result.error.has_value()) {
        payload["error"] = *result.error;
    }
    return payload;
}

json common_tool_plan_get_result_to_json(
        const common_tool_plan_get_payload & result) {
    json steps = json::array();
    for (const auto & step : result.steps) {
        json entry = {
            {"id", step.id},
            {"title", step.title},
            {"objective", step.objective},
            {"status", step.status},
            {"selected_tool", step.selected_tool},
        };
        steps.push_back(std::move(entry));
    }

    json payload = {
        {"plan_id", result.plan_id},
        {"version", result.version},
        {"goal", result.goal},
        {"active_step", result.active_step},
        {"next_action", result.next_action},
        {"steps", std::move(steps)},
    };
    if (result.history_count.has_value()) {
        payload["history_count"] = *result.history_count;
    }
    return payload;
}

json common_tool_chat_failure_payload_to_json(
        const std::string & code,
        const std::string & message,
        bool retryable,
        common_tool_failure_class failure_class) {
    return {
        {"ok", false},
        {"error", {
            {"code", code},
            {"message", message},
            {"retryable", retryable},
            {"class", common_tool_failure_class_name(failure_class)},
        }},
    };
}

json common_tool_chat_success_payload_to_json(
        const std::string & output_json_or_text) {
    const auto value = json::parse(output_json_or_text, nullptr, false);
    return value.is_discarded()
        ? json({{"ok", true}, {"result_text", output_json_or_text}})
        : json({{"ok", true}, {"result", value}});
}
