#include "interaction-native.h"
#include "hash/hash.h"
#include <set>
#include "agent/tooling/contracts/schema-contract.h"
using json = nlohmann::ordered_json;
common_tool_execution_result common_agent_request_native_interaction(
        const std::shared_ptr<common_agent_interaction_state> & state, const std::string & arguments) {
    const auto fail = [](const std::string & code, const std::string & message) {
        return common_tool_execution_result::failure(code, common_tool_failure_class::validation, false, message);
    };
    if (!state || state->operation().empty()) return fail("tool.interaction.unavailable", "A resumable assignment is required to ask for input.");
    const auto value = json::parse(arguments, nullptr, false);
    if (!value.is_object() || arguments.size() > 32768) return fail("tool.interaction.invalid_arguments", "Question must be a bounded object.");
    const std::set<std::string> fields{"kind", "title", "message", "reason", "schema", "recommended"};
    for (const auto & item : value.items()) if (!fields.count(item.key())) return fail("tool.interaction.invalid_arguments", "Unexpected question field.");
    for (const auto * field : {"title", "message"})
        if (!value.contains(field) || !value[field].is_string() || value[field].get_ref<const std::string &>().empty() ||
            value[field].get_ref<const std::string &>().size() > (std::string(field) == "title" ? 256 : 4096))
            return fail("tool.interaction.invalid_arguments", "Question needs a bounded title and message.");
    const auto kind = value.value("kind", json("clarification"));
    if (kind != "clarification" && kind != "decision") return fail("tool.interaction.invalid_kind", "A model question cannot issue approval.");
    if (!value.contains("schema") || !value["schema"].is_object() ||
            (value.contains("reason") && (!value["reason"].is_string() || value["reason"].get_ref<const std::string &>().size() > 1024)) ||
            (value.contains("recommended") && !value["recommended"].is_object()))
        return fail("tool.interaction.invalid_arguments", "Invalid question schema or presentation metadata.");
    if (value.contains("recommended")) {
        auto recommendation_schema = value["schema"];
        recommendation_schema.erase("required");
        recommendation_schema["additionalProperties"] = false;
        std::string normalized, error;
        if (!common_schema_normalize_and_validate_object(value["recommended"].dump(), recommendation_schema.dump(), normalized, error))
            return fail("tool.interaction.invalid_recommendation", error);
    }
    const auto key = state->operation() + ":native";
    const auto request_id = "native:" + hash_sha256_hex(key.data(), key.size()).substr(0, 32);
    const json presentation = {{"kind", kind}, {"title", value["title"]}, {"reason", value.value("reason", json(""))},
        {"recommended", value.value("recommended", json::object())}};
    const json requests = {{request_id, {{"method", "elicitation/create"}, {"params", {{"mode", "form"},
        {"message", value["message"]}, {"requestedSchema", value["schema"]},
        {"_meta", {{"io.llama-agent/interaction", presentation}}}}}}}};
    std::string error;
    if (!state->require(key, requests, value.dump(), {}, error, common_agent_interaction_origin::native_question))
        return fail("tool.interaction.invalid_question", error);
    if (const auto response = state->responses(key))
        return common_tool_execution_result::success(json{{"status", "answered"}, {"kind", kind}, {"title", value["title"]}, {"answer", response->at(request_id)}}.dump());
    return common_tool_execution_result::success(json{{"status", "input_required"}, {"kind", kind}, {"title", value["title"]}}.dump());
}
