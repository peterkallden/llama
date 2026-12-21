#include "learning-source.h"
#include "../../daemon/agent-daemon-flydelta-internal.h"

namespace agent_daemon_flydelta_internal {

bool daemon_flydelta_persist_learning_source(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_teaching_relation & relation,
        const daemon_flydelta_learning_source & source,
        common_flydelta_teaching_relation & persisted_relation,
        std::string & error) {
    error.clear();
    const std::set<std::string> classes{"unknown", "natural_observation", "controlled_experiment"};
    const std::set<std::string> splits{"unassigned", "discovery", "train", "calibration", "evaluation", "retention"};
    if (!provider || !common_flydelta_teaching_relation_validate(relation, error) || !relation.host_approved ||
            relation.status != common_flydelta_teaching_relation_status::resolved ||
            !classes.count(source.source_class) || !splits.count(source.producer_split) ||
            source.family.empty() || source.family.size() > 512 || !source.verifier.is_object() || source.verifier.empty()) {
        if (error.empty()) error = "Learning source requires an approved relation and explicit bounded provenance/verifier";
        return false;
    }
    const std::set<std::string> expected = relation.positive_only
        ? std::set<std::string>{"conditioned"} : std::set<std::string>{"baseline", "conditioned", "control"};
    std::map<std::string, json> documents;
    for (const auto & item : source.contexts) {
        const auto & generation = item.second.generation;
        if (item.second.output_format != common_agent_tool_output_format::compact_dsl || !item.second.presentation_prepared || !expected.count(item.first) || generation.messages.empty() ||
                !generation.tools.empty() || item.second.verification_tools.empty() ||
                generation.tool_choice != COMMON_CHAT_TOOL_CHOICE_NONE ||
                !generation.json_schema.empty() || !generation.grammar.empty() ||
                generation.flydelta_activation || generation.residual_patch || generation.recirculation ||
                generation.recirculation_experiment_mode || !generation.input_resources.empty() || generation.resource_chunk ||
                generation.options.n_predict <= 0) {
            error = "Learning source requires complete unmodified prepared textual generation inputs";
            return false;
        }
        // The host supplies the exact post-presentation messages and the schemas
        // used to parse that response. Do not render or append demonstrations here.
        const json chat{{"messages", json::parse(common_chat_msgs_to_json_oaicompat(generation.messages).dump())},
            {"model_tools", json::parse(common_chat_tools_to_json_oaicompat(item.second.verification_tools).dump())},
            {"tool_output_format", "dsl"}, {"tool_presentation_prepared", true}, {"n_predict", generation.options.n_predict}};
        if (chat.dump().size() > 4U * 1024U * 1024U) { error = "Learning context exceeds byte budget"; return false; }
        documents[item.first] = {{"schema", "flydelta-learning-context.v1"},
            {"capture_mode", "model_generation"}, {"chat", chat},
            {"trace_id", generation.trace_id.value_or("")}};
    }
    if (documents.size() != expected.size() || source.verifier.dump().size() > 1024U * 1024U) {
        error = "Learning source has incomplete roles or oversized verifier";
        return false;
    }
    auto recorded = relation;
    const auto put = [&](const json & value, const std::string & purpose, std::string & reference) {
        const auto text = value.dump();
        return daemon_flydelta_put_json_resource(provider,
            "learning-source-" + hash_sha256_hex(text.data(), text.size()).substr(0, 24) + ".json",
            purpose, relation.id, text, reference, error);
    };
    for (const auto & item : documents) {
        auto * reference = item.first == "baseline" ? &recorded.baseline_ref :
            item.first == "conditioned" ? &recorded.conditioned_ref : &recorded.control_ref;
        auto document = item.second;
        document["parent_ref"] = *reference;
        if (!put(document, "flydelta_learning_context", *reference)) return false;
    }
    if (!put(source.verifier, "flydelta_learning_verifier", recorded.verifier_ref)) return false;
    const json metadata{{"schema", "flydelta-learning-source.v1"}, {"source_class", source.source_class},
        {"producer_split", source.producer_split}, {"family", source.family},
        {"task_key", relation.task_fingerprint}, {"parent_relation_ref", relation.id}};
    return daemon_flydelta_persist_teaching_relation(provider->resources, provider->authority,
        recorded, persisted_relation, error, &metadata);
}

} // namespace agent_daemon_flydelta_internal
