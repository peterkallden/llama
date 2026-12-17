#pragma once

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace alc {
inline double log_partition(const std::vector<float> & values) {
    if (values.empty()) throw std::invalid_argument("empty logits");
    const double maximum = *std::max_element(values.begin(), values.end());
    double sum = 0;
    for (float value : values) {
        if (!std::isfinite(value)) throw std::invalid_argument("non-finite logits");
        sum += std::exp(value - maximum);
    }
    return maximum + std::log(sum);
}

inline std::vector<std::vector<double>> distribution_gram(const std::vector<float> & reference,
        const std::vector<std::vector<double>> & derivatives, bool fisher) {
    const double partition = log_partition(reference);
    if (derivatives.empty() || derivatives.size() > 5) throw std::invalid_argument("invalid derivative count");
    std::vector<double> means(derivatives.size(), 0);
    for (size_t j = 0; j < derivatives.size(); ++j) {
        if (derivatives[j].size() != reference.size()) throw std::invalid_argument("derivative dimension mismatch");
        for (size_t k = 0; k < reference.size(); ++k) {
            if (!std::isfinite(derivatives[j][k])) throw std::invalid_argument("non-finite derivative");
            if (fisher) means[j] += std::exp(reference[k] - partition) * derivatives[j][k];
        }
    }
    std::vector<std::vector<double>> gram(derivatives.size(), std::vector<double>(derivatives.size()));
    for (size_t i = 0; i < derivatives.size(); ++i) for (size_t j = 0; j <= i; ++j) {
        double value = 0;
        for (size_t k = 0; k < reference.size(); ++k) {
            value += (fisher ? std::exp(reference[k] - partition) : 1.0) *
                (derivatives[i][k] - means[i]) * (derivatives[j][k] - means[j]);
        }
        if (!std::isfinite(value)) throw std::invalid_argument("non-finite sensitivity Gram matrix");
        gram[i][j] = gram[j][i] = value;
    }
    return gram;
}

inline std::vector<size_t> top_indices(const std::vector<float> & values, size_t count) {
    std::vector<size_t> indices(values.size());
    std::iota(indices.begin(), indices.end(), 0);
    count = std::min(count, indices.size());
    std::partial_sort(indices.begin(), indices.begin() + count, indices.end(), [&](size_t a, size_t b) {
        return values[a] == values[b] ? a < b : values[a] > values[b];
    });
    indices.resize(count);
    return indices;
}

struct distribution_metrics {
    double max_abs = 0, rmse = 0, kl = 0, top10_overlap = 0;
    bool top1_agreement = false;
    size_t reference_top1 = 0, candidate_top1 = 0;
    int reference_choice = -1, candidate_choice = -1;
    double candidate_choice_mass = 0;
};

inline distribution_metrics compare_logits(const std::vector<float> & reference,
        const std::vector<float> & candidate, const std::vector<int> & choices = {}) {
    if (reference.size() != candidate.size()) throw std::invalid_argument("logit dimension mismatch");
    const double zr = log_partition(reference), zc = log_partition(candidate);
    distribution_metrics result;
    double squared = 0;
    for (size_t i = 0; i < reference.size(); ++i) {
        const double difference = double(reference[i]) - candidate[i];
        result.max_abs = std::max(result.max_abs, std::abs(difference));
        squared += difference * difference;
        const double lr = reference[i] - zr, lc = candidate[i] - zc;
        result.kl += std::exp(lr) * (lr - lc);
    }
    result.kl = std::max(0.0, result.kl);
    result.rmse = std::sqrt(squared / reference.size());
    const auto rt = top_indices(reference, 10), ct = top_indices(candidate, 10);
    result.reference_top1 = rt.front();
    result.candidate_top1 = ct.front();
    result.top1_agreement = rt.front() == ct.front();
    for (size_t index : ct) if (std::find(rt.begin(), rt.end(), index) != rt.end()) result.top10_overlap += 1.0 / ct.size();
    for (size_t i = 0; i < choices.size(); ++i) {
        const int id = choices[i];
        if (id < 0 || size_t(id) >= reference.size()) throw std::invalid_argument("choice token out of range");
        if (std::find(choices.begin(), choices.begin() + i, id) != choices.begin() + i) throw std::invalid_argument("duplicate choice token");
        if (result.reference_choice < 0 || reference[id] > reference[choices[result.reference_choice]]) result.reference_choice = int(i);
        if (result.candidate_choice < 0 || candidate[id] > candidate[choices[result.candidate_choice]]) result.candidate_choice = int(i);
        result.candidate_choice_mass += std::exp(candidate[id] - zc);
    }
    return result;
}

inline void require_replay_match(const std::vector<float> & reference, const std::vector<float> & candidate) {
    if (reference.size() != candidate.size()) throw std::runtime_error("replay dimension mismatch");
    for (size_t i = 0; i < reference.size(); ++i) {
        if (!std::isfinite(reference[i]) || !std::isfinite(candidate[i]) ||
                std::abs(double(reference[i]) - candidate[i]) > 1e-4 + 1e-4 * std::max(std::abs(reference[i]), std::abs(candidate[i]))) {
            throw std::runtime_error("reference/identity replay tolerance exceeded");
        }
    }
}
}
