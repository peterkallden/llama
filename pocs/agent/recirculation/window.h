#pragma once
#include "llama-backend.h"
#include <numeric>
#include <optional>

namespace recirculation {

struct window_result {
    std::vector<float> baseline_logits;
    std::vector<float> refined_logits;
    std::vector<uint8_t> baseline_state;
    std::vector<uint8_t> baseline_sequence_state;
    std::vector<uint8_t> refined_state;
    std::vector<uint8_t> refined_sequence_state;
    std::vector<float> patch_changes;
    std::vector<double> patch_displacement_norms;
    std::vector<std::optional<double>> patch_direction_cosines;
    std::vector<std::optional<double>> patch_norm_ratios;
    std::vector<std::optional<double>> downstream_projection_deltas;
    double downstream_change_norm = 0;
    std::optional<double> observation_change_norm;
    double original_destination_norm = 0;
    int64_t replay_wall_us = 0;
    double baseline_entropy = 0;
    double refined_entropy = 0;
    int32_t target_position = -1;
    unsigned completed_rounds = 0;
    bool committed = false;
    double trigger_signal = 0;
};

enum class window_target_mode { fixed, uncertainty, curvature };

struct window_patch_options {
    std::vector<float> initial_direction;
    std::vector<uint8_t> source_mask;
    bool update_from_source = true;
    double fixed_second_patch_norm = -1;
    std::vector<float> downstream_reference;
    int observation_layer = -1;
};

inline std::vector<float> window_masked_patch(const std::vector<float> & destination,
        const std::vector<float> & source, const std::vector<uint8_t> & mask, float alpha) {
    if (destination.empty() || source.size() != destination.size() || mask.size() != source.size() ||
            !std::isfinite(alpha) || alpha < 0) throw std::invalid_argument("invalid source mask request");
    double source_squared = 0, selected_squared = 0, destination_squared = 0;
    for (size_t i = 0; i < source.size(); ++i) {
        if (mask[i] > 1 || !std::isfinite(source[i]) || !std::isfinite(destination[i]))
            throw std::invalid_argument("invalid source mask values");
        source_squared += double(source[i]) * source[i];
        selected_squared += mask[i] ? double(source[i]) * source[i] : 0;
        destination_squared += double(destination[i]) * destination[i];
    }
    if (source_squared <= 1e-20 || selected_squared <= 1e-20 || destination_squared <= 1e-20)
        throw std::invalid_argument("source mask has zero norm");
    const double scale = double(alpha) * std::sqrt(destination_squared / selected_squared);
    std::vector<float> patch(source.size());
    for (size_t i = 0; i < source.size(); ++i) {
        const double value = double(destination[i]) + (mask[i] ? scale * source[i] : 0);
        if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
            throw std::invalid_argument("invalid masked patch");
        patch[i] = float(value);
    }
    return patch;
}

inline std::optional<double> window_downstream_projection_delta(const std::vector<float> & baseline,
        const std::vector<float> & refined, const std::vector<float> & reference) {
    if (baseline.size() != refined.size() || baseline.size() != reference.size() || baseline.empty())
        throw std::invalid_argument("invalid downstream projection vectors");
    double reference_squared = 0, dot = 0;
    for (size_t i = 0; i < reference.size(); ++i) {
        if (!std::isfinite(baseline[i]) || !std::isfinite(refined[i]) || !std::isfinite(reference[i]))
            throw std::invalid_argument("non-finite downstream projection vector");
        reference_squared += double(reference[i]) * reference[i];
        dot += (double(refined[i]) - baseline[i]) * reference[i];
    }
    if (!std::isfinite(reference_squared) || reference_squared <= 1e-20 || !std::isfinite(dot))
        return std::nullopt;
    return dot / std::sqrt(reference_squared);
}

inline double window_curvature(const std::vector<float> & before,
        const std::vector<float> & middle, const std::vector<float> & after) {
    if (before.size() != middle.size() || middle.size() != after.size() || before.empty()) return 0;
    double a2 = 0, b2 = 0, dot = 0;
    for (size_t i = 0; i < before.size(); ++i) {
        if (!std::isfinite(before[i]) || !std::isfinite(middle[i]) || !std::isfinite(after[i])) return 0;
        const double a = double(middle[i]) - before[i], b = double(after[i]) - middle[i];
        a2 += a * a; b2 += b * b; dot += a * b;
    }
    if (a2 <= 1e-20 || b2 <= 1e-20) return 0;
    return std::sqrt(std::max(0.0, 2.0 - 2.0 * std::clamp(dot / std::sqrt(a2 * b2), -1.0, 1.0)));
}

inline int32_t window_select_target(const std::vector<double> & entropies,
        const std::vector<std::vector<float>> & destinations, window_target_mode mode,
        double threshold, double & selected_signal) {
    selected_signal = 0;
    if (entropies.size() != destinations.size() || entropies.size() < 4 ||
            !std::isfinite(threshold) || threshold < 0) return -1;
    for (size_t i = 2; i + 1 < entropies.size(); ++i) {
        const double signal = mode == window_target_mode::uncertainty ? entropies[i] - entropies[i - 1] :
            window_curvature(destinations[i - 2], destinations[i - 1], destinations[i]);
        if (std::isfinite(signal) && signal > 0 && signal >= threshold) {
            selected_signal = signal;
            return int32_t(i);
        }
    }
    return -1;
}

inline std::vector<uint8_t> window_state(llama_context * ctx) {
    const size_t size = llama_state_get_size(ctx);
    if (!size || size > 512ULL * 1024 * 1024) throw std::runtime_error("window state exceeds budget");
    std::vector<uint8_t> state(size);
    const size_t copied = llama_state_get_data(ctx, state.data(), state.size());
    if (!copied || copied > state.size()) throw std::runtime_error("window state capture failed");
    state.resize(copied);
    return state;
}

inline std::vector<uint8_t> window_sequence_state(llama_context * ctx) {
    const size_t size = llama_state_seq_get_size(ctx, 0);
    if (!size || size > 512ULL * 1024 * 1024) throw std::runtime_error("window sequence state exceeds budget");
    std::vector<uint8_t> state(size);
    if (llama_state_seq_get_data(ctx, state.data(), state.size(), 0) != size)
        throw std::runtime_error("window sequence state capture failed");
    return state;
}

inline void window_restore(llama_context * ctx, const std::vector<uint8_t> & state) {
    if (state.empty() || llama_state_set_data(ctx, state.data(), state.size()) != state.size())
        throw std::runtime_error("window state restore failed");
}

inline double window_entropy(const std::vector<float> & logits) {
    if (logits.empty()) throw std::runtime_error("missing window logits");
    double top = -std::numeric_limits<double>::infinity();
    for (float value : logits) {
        if (!std::isfinite(value)) throw std::runtime_error("invalid window logits");
        top = std::max(top, double(value));
    }
    double sum = 0, weighted = 0;
    for (float value : logits) {
        const double weight = std::exp(double(value) - top);
        sum += weight;
        weighted += weight * (double(value) - top);
    }
    return (std::log(sum) - weighted / sum) / std::log(double(logits.size()));
}

inline std::vector<float> window_next_patch(const std::vector<float> & previous,
        const std::vector<float> & original_destination, const std::vector<float> & source,
        float alpha, float damping) {
    if (previous.size() != original_destination.size() || source.size() != previous.size() ||
            !std::isfinite(damping) || damping <= 0 || damping > 1) throw std::runtime_error("invalid refinement state");
    std::vector<float> candidate;
    float source_norm = 0, destination_norm = 0;
    if (!recirculation_mix(original_destination.data(), source.data(), source.size(), alpha, 1.0f,
            candidate, source_norm, destination_norm) || destination_norm <= 0) throw std::runtime_error("invalid refinement source");
    double squared = 0;
    for (size_t i = 0; i < candidate.size(); ++i) {
        const double value = (1.0 - damping) * previous[i] + damping * candidate[i];
        if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
            throw std::runtime_error("invalid refinement patch");
        candidate[i] = float(value);
        squared += value * value;
    }
    if (std::sqrt(squared) > 2.0 * destination_norm) throw std::runtime_error("refinement patch norm exceeded");
    return candidate;
}

inline double window_patch_displacement_norm(const std::vector<float> & patch,
        const std::vector<float> & destination) {
    if (patch.size() != destination.size() || patch.empty()) throw std::invalid_argument("invalid patch geometry");
    double squared = 0;
    for (size_t i = 0; i < patch.size(); ++i) {
        const double delta = double(patch[i]) - destination[i];
        if (!std::isfinite(delta)) throw std::invalid_argument("invalid patch geometry");
        squared += delta * delta;
    }
    if (!std::isfinite(squared)) throw std::invalid_argument("invalid patch geometry");
    return std::sqrt(squared);
}

inline double window_patch_direction_cosine(const std::vector<float> & before,
        const std::vector<float> & after, const std::vector<float> & destination) {
    const double first = window_patch_displacement_norm(before, destination);
    const double second = window_patch_displacement_norm(after, destination);
    if (first <= 1e-20 || second <= 1e-20) throw std::invalid_argument("undefined patch direction");
    double dot = 0;
    for (size_t i = 0; i < before.size(); ++i)
        dot += (double(before[i]) - destination[i]) * (double(after[i]) - destination[i]);
    return std::clamp(dot / (first * second), -1.0, 1.0);
}

// The caller owns fixed tokens. The last window token must follow the patch.
inline window_result run_window(llama_model * model, const recirculation_config & config,
        const std::vector<llama_token> & prefix, const std::vector<llama_token> & window,
        size_t target_offset, unsigned rounds, float damping = 0.5f,
        window_target_mode mode = window_target_mode::fixed, double threshold = 0,
        uint32_t context_capacity = 0, int threads = 1,
        uint32_t batch_capacity = 1, uint32_t ubatch_capacity = 1, bool batch_prefix = false,
        const window_patch_options & patch_options = {}) {
    const auto started = std::chrono::steady_clock::now();
    if (!model || patch_options.observation_layer >= llama_model_n_layer(model) || patch_options.observation_layer < -1 ||
            (patch_options.observation_layer >= 0 && mode != window_target_mode::fixed))
        throw std::invalid_argument("invalid observation layer");
    const auto & initial_direction = patch_options.initial_direction;
    const double fixed_second_patch_norm = patch_options.fixed_second_patch_norm;
    if (!model || window.size() < 4 || window.size() > 8 ||
            (mode == window_target_mode::fixed && (target_offset < 2 || target_offset + 1 >= window.size())) ||
            rounds < 1 || rounds > 3 ||
            !std::isfinite(fixed_second_patch_norm) ||
            (fixed_second_patch_norm != -1 && (fixed_second_patch_norm < 0 || patch_options.update_from_source ||
                initial_direction.empty() || rounds != 2)) ||
            !recirculation_config_valid(config, llama_model_n_layer(model), llama_model_n_embd(model)) ||
            prefix.size() + window.size() > 640) throw std::invalid_argument("invalid window request");
    const uint32_t minimum_capacity = uint32_t(prefix.size() + window.size() + 1);
    const uint32_t capacity = context_capacity ? context_capacity : minimum_capacity;
    if (capacity < minimum_capacity || threads < 1) throw std::invalid_argument("invalid trial context capacity");
    llama_backend baseline(model, config, capacity, threads, batch_capacity, ubatch_capacity);
    capture values;
    if (batch_prefix) {
        if (!baseline.prefill(prefix)) throw std::runtime_error("window batch prefix decode failed");
    } else {
        for (size_t i = 0; i < prefix.size(); ++i)
            if (!baseline.first(prefix[i], int32_t(i), false, values)) throw std::runtime_error("window prefix decode failed");
    }
    const auto prefix_state = window_state(baseline.context());
    window_result result;
    std::vector<double> entropies;
    std::vector<std::vector<float>> destinations;
    capture original;
    std::vector<float> observation_baseline;
    for (size_t i = 0; i < window.size(); ++i) {
        const int32_t pos = int32_t(prefix.size() + i);
        capture current;
        if (i == target_offset && patch_options.observation_layer >= 0)
            llama_set_embeddings_layer_inp(baseline.context(), patch_options.observation_layer, true);
        if (!baseline.first(window[i], pos, mode != window_target_mode::fixed || i == target_offset, current))
            throw std::runtime_error("window baseline decode failed");
        if (i == target_offset && patch_options.observation_layer >= 0) {
            const auto * row = llama_get_embeddings_layer_inp_row(baseline.context(), patch_options.observation_layer, 0, pos);
            if (!row) throw std::runtime_error("missing observation capture");
            observation_baseline.assign(row, row + llama_model_n_embd(model));
            llama_set_embeddings_layer_inp(baseline.context(), patch_options.observation_layer, false);
        }
        entropies.push_back(window_entropy(current.logits));
        destinations.push_back(current.destination);
        if (mode == window_target_mode::fixed && i == target_offset) original = current;
        result.baseline_logits = std::move(current.logits);
        baseline.clear_hooks();
    }
    result.baseline_state = window_state(baseline.context());
    result.baseline_sequence_state = window_sequence_state(baseline.context());
    result.baseline_entropy = window_entropy(result.baseline_logits);
    if (mode != window_target_mode::fixed) {
        const int32_t selected = window_select_target(entropies, destinations, mode, threshold, result.trigger_signal);
        if (selected < 0) {
            result.replay_wall_us = std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now() - started).count();
            return result;
        }
        target_offset = size_t(selected);
        // Recompute the selected row from the immutable prefix so the capture
        // retains its source vector after the baseline loop has completed.
        llama_backend probe(model, config, capacity, threads, batch_capacity, ubatch_capacity);
        window_restore(probe.context(), prefix_state);
        for (size_t i = 0; i <= target_offset; ++i) {
            capture current;
            if (!probe.first(window[i], int32_t(prefix.size() + i), i == target_offset, current))
                throw std::runtime_error("window target capture failed");
            if (i == target_offset) original = std::move(current);
            probe.clear_hooks();
        }
    }
    result.target_position = int32_t(prefix.size() + target_offset);
    float sn = 0, dn = 0;
    std::vector<float> patch;
    if (original.destination.empty() || original.source.size() != original.destination.size() ||
            !recirculation_mix(original.destination.data(), original.source.data(), original.source.size(),
                config.alpha, 1.0f, patch, sn, dn) || dn <= 0) throw std::runtime_error("window capture invalid");
    if (!initial_direction.empty()) {
        std::vector<float> scaled;
        if (initial_direction.size() != original.destination.size() ||
                !recirculation_rescale_norm(initial_direction, config.alpha * dn, scaled))
            throw std::invalid_argument("invalid experimental direction");
        for (size_t i = 0; i < patch.size(); ++i) {
            const double value = double(original.destination[i]) + scaled[i];
            if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
                throw std::invalid_argument("invalid experimental patch");
            patch[i] = float(value);
        }
    }
    if (!patch_options.source_mask.empty()) {
        if (!initial_direction.empty() || rounds != 1 || config.beta != 1.0f)
            throw std::invalid_argument("source mask requires one ordinary beta-one round");
        patch = window_masked_patch(original.destination, original.source, patch_options.source_mask, config.alpha);
    }
    result.original_destination_norm = dn;
    result.patch_displacement_norms.push_back(window_patch_displacement_norm(patch, original.destination));
    for (unsigned round = 0; round < rounds; ++round) {
        llama_backend trial(model, config, capacity, threads, batch_capacity, ubatch_capacity);
        window_restore(trial.context(), prefix_state);
        capture patched;
        for (size_t i = 0; i < window.size(); ++i) {
            const int32_t pos = int32_t(prefix.size() + i);
            capture current;
            if (i == target_offset) {
                bool matched = false;
                if (patch_options.observation_layer >= 0)
                    llama_set_embeddings_layer_inp(trial.context(), patch_options.observation_layer, true);
                if (!trial.patched(window[i], pos, patch, matched, &current) || !matched)
                    throw std::runtime_error("window patch failed");
                if (patch_options.observation_layer >= 0) {
                    const auto * row = llama_get_embeddings_layer_inp_row(trial.context(), patch_options.observation_layer, 0, pos);
                    if (!row) throw std::runtime_error("missing patched observation capture");
                    std::vector<float> observed(row, row + llama_model_n_embd(model));
                    result.observation_change_norm = window_patch_displacement_norm(observed, observation_baseline);
                    llama_set_embeddings_layer_inp(trial.context(), patch_options.observation_layer, false);
                }
                patched = current;
            } else if (!trial.first(window[i], pos, false, current)) throw std::runtime_error("window trial decode failed");
            result.refined_logits = std::move(current.logits);
            trial.clear_hooks();
        }
        result.refined_state = window_state(trial.context());
        result.refined_sequence_state = window_sequence_state(trial.context());
        result.refined_entropy = window_entropy(result.refined_logits);
        result.completed_rounds = round + 1;
        double downstream_squared = 0;
        if (patched.source.size() != original.source.size()) throw std::runtime_error("downstream capture width changed");
        for (size_t j = 0; j < original.source.size(); ++j) {
            const double delta = double(patched.source[j]) - original.source[j];
            downstream_squared += delta * delta;
        }
        result.downstream_change_norm = std::sqrt(downstream_squared);
        if (!patch_options.downstream_reference.empty())
            result.downstream_projection_deltas.push_back(window_downstream_projection_delta(
                original.source, patched.source, patch_options.downstream_reference));
        if (round + 1 < rounds) {
            auto next = patch_options.update_from_source ? window_next_patch(patch, original.destination, patched.source, config.alpha, damping) : patch;
            if (!patch_options.update_from_source && fixed_second_patch_norm >= 0)
                next = window_next_patch(patch, original.destination, initial_direction,
                    float(fixed_second_patch_norm / dn), 1.0f);
            double change = 0;
            for (size_t i = 0; i < patch.size(); ++i) change += double(next[i] - patch[i]) * (next[i] - patch[i]);
            result.patch_changes.push_back(float(std::sqrt(change)));
            const double previous_norm = result.patch_displacement_norms.back();
            const double next_norm = window_patch_displacement_norm(next, original.destination);
            result.patch_displacement_norms.push_back(next_norm);
            result.patch_norm_ratios.push_back(previous_norm > 1e-20 ?
                std::optional<double>(next_norm / previous_norm) : std::nullopt);
            result.patch_direction_cosines.push_back(previous_norm > 1e-20 && next_norm > 1e-20 ?
                std::optional<double>(window_patch_direction_cosine(patch, next, original.destination)) : std::nullopt);
            patch = std::move(next);
        }
    }
    result.committed = result.refined_entropy <= result.baseline_entropy - 0.001;
    result.replay_wall_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - started).count();
    return result;
}
}
