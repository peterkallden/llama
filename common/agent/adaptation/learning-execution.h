#pragma once

#include <nlohmann/json.hpp>
#include <string>

// Identity of the execution that produced an observation. Neither a base
// execution nor a successful generation certifies original-reference data.
struct common_learning_execution_identity {
    std::string kind = "unknown"; // base, alc, other, unknown
    std::string model_sha256;
    std::string profile_id;
    std::string tokenizer_fingerprint;
    std::string template_fingerprint;
    std::string execution_context_fingerprint;
    std::string alc_version;
    std::string alc_artifact_sha256;
};

inline nlohmann::ordered_json common_learning_execution_json(const common_learning_execution_identity & value) {
    return {{"kind", value.kind}, {"model_sha256", value.model_sha256}, {"profile_id", value.profile_id},
        {"tokenizer_fingerprint", value.tokenizer_fingerprint}, {"template_fingerprint", value.template_fingerprint},
        {"execution_context_fingerprint", value.execution_context_fingerprint},
        {"alc_version", value.alc_version}, {"alc_artifact_sha256", value.alc_artifact_sha256}};
}

inline bool common_learning_execution_known(const common_learning_execution_identity & value) {
    const auto digest = [](const std::string & text) {
        return text.size() == 64 && text.find_first_not_of("0123456789abcdef") == std::string::npos;
    };
    return (value.kind == "base" || value.kind == "alc") && digest(value.model_sha256) &&
        digest(value.tokenizer_fingerprint) && digest(value.template_fingerprint) &&
        digest(value.execution_context_fingerprint) &&
        (value.kind != "alc" || (!value.alc_version.empty() && digest(value.alc_artifact_sha256))) &&
        (value.kind != "base" || (value.alc_version.empty() && value.alc_artifact_sha256.empty()));
}
