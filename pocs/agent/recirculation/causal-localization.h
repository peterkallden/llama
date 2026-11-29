#pragma once
#include "historical-window.h"

namespace recirculation {
struct causal_trace_run {
    double margin = 0;
    std::vector<double> expected, incorrect;
    std::vector<float> captured;
};

inline causal_trace_run causal_trace(llama_model * model, const experiment_case & item,
        recirculation_config config, size_t position, const std::vector<float> & patch = {}) {
    if (position >= item.prompt_tokens.size()) throw std::invalid_argument("invalid causal position");
    if (!patch.empty()) {
        if (patch.size() != size_t(llama_model_n_embd(model))) throw std::invalid_argument("causal patch width mismatch");
        for (float value : patch) if (!std::isfinite(value)) throw std::invalid_argument("non-finite causal patch");
    }
    causal_trace_run result;
    const auto branch = [&](const std::string & answer, std::vector<double> & logprobs) {
        const auto tokens = experiment_tokenize(model, item.prompt + answer);
        if (tokens.size() <= item.prompt_tokens.size() || tokens.size() > 640 ||
                !std::equal(item.prompt_tokens.begin(), item.prompt_tokens.end(), tokens.begin()))
            throw std::runtime_error("causal continuation changed prefix");
        llama_backend host(model, config, uint32_t(tokens.size()+1));
        std::vector<float> logits;
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (i >= item.prompt_tokens.size())
                logprobs.push_back(recirculation_token_log_probability(logits, tokens[i]));
            if (i+1 == tokens.size()) break;
            if (!host.ready(int32_t(i))) throw std::runtime_error("causal KV position mismatch");
            capture current;
            if (i == position && !patch.empty()) {
                bool matched = false;
                if (!host.patched(tokens[i], int32_t(i), patch, matched, &current) || !matched)
                    throw std::runtime_error("causal patch not applied");
            } else {
                if (!host.first(tokens[i], int32_t(i), i == position, current))
                    throw std::runtime_error("causal decode failed");
                if (i == position) result.captured = current.destination;
            }
            logits = std::move(current.logits);
            host.clear_hooks();
        }
    };
    branch(item.expected, result.expected);
    branch(item.incorrect, result.incorrect);
    result.margin = std::accumulate(result.expected.begin(), result.expected.end(), 0.0) -
        std::accumulate(result.incorrect.begin(), result.incorrect.end(), 0.0);
    return result;
}

inline void causal_localization(llama_model * model, const std::vector<experiment_case> & cases,
        recirculation_config config, std::ostream & trace) {
    // Matched natural contrasts, not noise-corrupted factual recall.
    if (cases.size() < 3) throw std::invalid_argument("causal pairs required");
    for (size_t n = 0; n + 1 < cases.size(); n += 2) {
        const auto & reference = cases[n];
        auto contrast = cases[n+1];
        if (reference.target_position < 6 || reference.target_position != contrast.target_position || reference.prompt_tokens.size() != contrast.prompt_tokens.size())
            throw std::runtime_error("causal pair token counts differ");
        contrast.expected = reference.expected;
        contrast.incorrect = reference.incorrect;
        for (size_t layer : {2u, 7u, 14u}) {
            config.destination_layer_input = layer;
            config.source_layer_input = layer+1;
            for (size_t position : {size_t(reference.target_position-6), size_t(reference.target_position), reference.prompt_tokens.size()-2}) {
                const auto start = std::chrono::steady_clock::now();
                const auto clean = causal_trace(model, reference, config, position);
                const auto base = causal_trace(model, contrast, config, position);
                const auto self = causal_trace(model, contrast, config, position, base.captured);
                const auto restored = causal_trace(model, contrast, config, position, clean.captured);
                if (std::abs(self.margin-base.margin)>1e-4) throw std::runtime_error("causal self replacement differs");
                trace << experiment_json{{"event","causal_localization"},{"reference",reference.id},
                    {"contrast",contrast.id},{"layer",layer},{"position",position},
                    {"reference_margin",clean.margin},{"contrast_margin",base.margin},
                    {"patched_margin",restored.margin},{"restoration_gain",restored.margin-base.margin},
                    {"expected_logprobs",restored.expected},{"incorrect_logprobs",restored.incorrect},
                    {"wall_us",std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()},
                    {"self_replacement_checked",true},{"learning_eligible",false}}.dump() << std::endl;
            }
        }
    }
}
}
