#include "agent/adaptation/learning-domain-policy.h"
#include <cmath>
#include <stdexcept>

#include <algorithm>

namespace {

std::string tool_family(const std::string & name) {
    const auto separator = name.find_first_of("._");
    return separator == std::string::npos ? name : name.substr(0, separator);
}

bool has_signal(
        const common_agent_result & result,
        common_learning_signal_type type) {
    return std::any_of(result.learning_signals.begin(), result.learning_signals.end(),
        [type](const auto & signal) { return signal.type == type; });
}

} // namespace

bool common_learning_domain_policy_allows(
        const common_learning_domain_policy & policy,
        const common_agent_request & request,
        const common_plan_state & plan,
        const common_agent_result & result) {
    (void) request;
    (void) plan;
    if (!policy.configured) return true;

    if (policy.planning && has_signal(result, common_learning_signal_type::planning_revision)) return true;

    for (const auto & signal : result.learning_signals) {
        if (signal.tool_name.empty()) continue;
        const auto family = signal.tool_family.empty() ? tool_family(signal.tool_name) : signal.tool_family;
        const auto override = policy.tool_use_families.find(family);
        const bool enabled = override == policy.tool_use_families.end()
            ? policy.tool_use : override->second;
        if (enabled) return true;
    }

    if (policy.research && (has_signal(result, common_learning_signal_type::research_verification) ||
            result.research_verification.has_value())) {
        return true;
    }
    if (policy.procedure_learning && (has_signal(result, common_learning_signal_type::procedure_verification) ||
            has_signal(result, common_learning_signal_type::blueprint_verification))) {
        return true;
    }
    return false;
}


nlohmann::ordered_json common_learning_review_policy_json(const common_learning_review_policy & policy) {
    using json = nlohmann::ordered_json;
    json stages = json::object();
    for (const auto & item : policy.stages) stages[item.first] = {
        {"min_confidence", item.second.min_confidence}, {"min_reuse", item.second.min_reuse}};
    return {{"mode",policy.mode},{"partition",policy.partition},{"min_confidence",policy.thresholds.min_confidence},
        {"min_reuse",policy.thresholds.min_reuse},{"stages",stages},{"max_candidates",policy.max_candidates},
        {"max_context_chars",policy.max_context_chars},{"n_predict",policy.n_predict}};
}
bool common_learning_review_policy_parse(const nlohmann::ordered_json & value,
        common_learning_review_policy & policy, std::string & error) {
    using json = nlohmann::ordered_json;
    try {
        if (!value.is_object()) throw std::invalid_argument("review policy must be an object");
        auto merged = common_learning_review_policy_json(common_learning_review_policy{});
        for (const auto & item : value.items()) {
            if (!merged.contains(item.key())) throw std::invalid_argument("unknown review policy field");
            merged[item.key()] = item.value();
        }
        common_learning_review_policy parsed;
        parsed.mode = merged.at("mode").get<std::string>();
        if (parsed.mode != "collect_only" && parsed.mode != "ask" && parsed.mode != "always_train")
            throw std::invalid_argument("review mode must be collect_only, ask or always_train");
        parsed.partition = merged.at("partition").get<std::string>();
        if (parsed.partition != "train" && parsed.partition != "discovery" && parsed.partition != "calibration" &&
                parsed.partition != "evaluation" && parsed.partition != "retention") throw std::invalid_argument("invalid review partition");
        const auto thresholds = [](const json & v) {
            common_learning_review_thresholds result;
            if (!v.is_object()) throw std::invalid_argument("review thresholds must be an object");
            for (const auto & item : v.items()) {
                if (item.key() != "min_confidence" && item.key() != "min_reuse")
                    throw std::invalid_argument("unknown review threshold");
                if (!item.value().is_number() || item.value().get<double>() < 0 || item.value().get<double>() > 1 ||
                        !std::isfinite(item.value().get<double>())) throw std::invalid_argument("review score must be within [0,1]");
            }
            result.min_confidence = v.value("min_confidence", result.min_confidence);
            result.min_reuse = v.value("min_reuse", result.min_reuse);
            return result;
        };
        parsed.thresholds = thresholds({{"min_confidence",merged["min_confidence"]},{"min_reuse",merged["min_reuse"]}});
        if (!merged["stages"].is_object() || merged["stages"].size() > 32) throw std::invalid_argument("invalid review stages");
        for (const auto & item : merged["stages"].items()) {
            if (item.key().empty() || item.key().size() > 64) throw std::invalid_argument("invalid review stage name");
            if (!item.value().is_object()) throw std::invalid_argument("review thresholds must be an object");
            json inherited = {{"min_confidence",parsed.thresholds.min_confidence},{"min_reuse",parsed.thresholds.min_reuse}};
            inherited.update(item.value());
            parsed.stages[item.key()] = thresholds(inherited);
        }
        for (const auto & item : {std::make_pair("max_candidates",4), {"max_context_chars",65536}, {"n_predict",2048}}) {
            const auto & v = merged[item.first];
            if (!v.is_number_integer() || v.get<int64_t>() < 1 || v.get<int64_t>() > item.second)
                throw std::invalid_argument("invalid review budget");
        }
        parsed.max_candidates = merged["max_candidates"].get<size_t>();
        parsed.max_context_chars = merged["max_context_chars"].get<size_t>();
        parsed.n_predict = merged["n_predict"].get<int>();
        policy = std::move(parsed); error.clear(); return true;
    } catch (const std::exception & exception) { error = exception.what(); return false; }
}
