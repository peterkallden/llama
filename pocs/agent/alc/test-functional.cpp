#include "functional-metrics.h"
#include "functional-calibration.h"
#include <cassert>
#include <limits>

static alc::response_profile response_fixture() {
    return {"numeric-fixture", 1, {{{0.1, 0.5, 1}, {0.01, 0.25, 1}, {0.02, 0.5, 2}}}};
}

static alc::calibration_context context_fixture(double coefficient, double outside, double residual = 0) {
    const double response = coefficient * coefficient * (coefficient < 0 ? 2 : 1);
    return {response_fixture(), {{{{coefficient}, outside}, 2 * response + 3 * outside + residual}}};
}

template<typename F> static void rejects(F action) {
    bool rejected = false;
    try { action(); } catch (const std::invalid_argument &) { rejected = true; }
    assert(rejected);
}

static void test_calibration() {
    alc::scale_discovery_config discovery;
    discovery.minimum = 1e-4; discovery.maximum = 1; discovery.expansion = 2;
    const auto scales = alc::discover_scales({{10, 0.2}, {20, 4}}, discovery);
    const auto scaled = alc::discover_scales({{100, 2}, {200, 40}}, discovery);
    const auto larger_errors = alc::discover_scales({{10, 0.4}, {20, 8}}, discovery);
    assert(scales == scaled && scales.front() == 0.01 && std::abs(scales.back() - 0.4) < 1e-12);
    for (size_t i = 0; i < scales.size(); ++i) assert(std::abs(larger_errors[i] - 2 * scales[i]) < 1e-12);
    rejects([&] { alc::discover_scales({{10, 0}}, discovery); });
    rejects([&] { alc::discover_scales({{0, 1}}, discovery); });
    alc::calibration_config config;
    config.max_relative_error = 2;
    config.max_outside_fraction = 1;
    config.target_upper_coverage = 0.8;
    config.minimum_validation_contexts = 3;
    const std::vector<alc::calibration_context> fitting = {
        context_fixture(0.25, 0), context_fixture(0.5, 0), context_fixture(0.25, 0.04), context_fixture(0.5, 0.04)};
    auto calibration = std::vector<alc::calibration_context>{
        context_fixture(0.25, 0.01, 0.1), context_fixture(0.25, 0.01, 0.2),
        context_fixture(0.25, 0.01, 0.3), context_fixture(0.25, 0.01, 0.4)};
    calibration[0].errors.push_back(context_fixture(0.5, 0.01, 0.7).errors.front());
    auto validation = std::vector<alc::calibration_context>{
        context_fixture(0.2, 0.01, 0.05), context_fixture(0.4, 0.01, 0.05), context_fixture(0.6, 0.01, 0.05)};
    const auto fitted = alc::calibrate(fitting, calibration, validation, config);
    assert(std::abs(fitted.response_scale - 2) < 1e-10 && std::abs(fitted.outside_scale - 3) < 1e-10);
    assert(fitted.calibration_contexts == 4 && std::abs(*fitted.upper_margin - 0.7) < 1e-10);
    assert(fitted.ranking_valid && fitted.magnitude_valid && *fitted.validation.rank_correlation > 0.999);
    const auto estimate = alc::estimate_impact(response_fixture(), {{-0.25}, 0.01}, fitted);
    assert(estimate.within_validated_domain && std::abs(*estimate.predicted_kl - 0.28) < 1e-10);
    assert(std::abs(*estimate.upper_kl - 0.98) < 1e-10);

    // Validation outcomes cannot change fitted coefficients or the separate uncertainty margin.
    for (auto & context : validation) context.errors.front().actual_kl += 100;
    const auto changed = alc::calibrate(fitting, calibration, validation, config);
    assert(changed.response_scale == fitted.response_scale && changed.outside_scale == fitted.outside_scale);
    assert(changed.upper_margin == fitted.upper_margin && !changed.magnitude_valid);
    assert(!alc::estimate_impact(response_fixture(), {{0.2}, 0.01}, changed).upper_kl);

    config.target_upper_coverage = 0.95;
    validation = {context_fixture(0.2, 0.01), context_fixture(0.4, 0.01), context_fixture(0.6, 0.01)};
    const auto small = alc::calibrate(fitting, calibration, validation, config);
    assert(!small.upper_margin && small.ranking_valid && !small.magnitude_valid);
    const auto ranking = alc::estimate_impact(response_fixture(), {{0.25}, 0.01}, small);
    assert(ranking.ranking_score && !ranking.predicted_kl && !ranking.upper_kl);

    auto wrong = response_fixture(); wrong.key = "different-numerical-mode";
    assert(!alc::estimate_impact(wrong, {{0.25}, 0.01}, fitted).within_validated_domain);
    assert(!alc::estimate_impact(response_fixture(), {{1.1}, 0}, fitted).within_validated_domain);
    assert(!alc::estimate_impact(response_fixture(), {{2.1}, 0}, fitted).within_validated_domain);
    rejects([&] { alc::estimate_impact(response_fixture(), {{0.1}, -1}, fitted); });
    wrong = response_fixture(); wrong.curves[0].amplitudes[1] = 0.1;
    rejects([&] { alc::estimate_impact(wrong, {{0.1}, 0}, fitted); });
    wrong = response_fixture(); wrong.curves[0].positive_kl[0] = std::numeric_limits<double>::quiet_NaN();
    rejects([&] { alc::estimate_impact(wrong, {{0.1}, 0}, fitted); });
    auto limited = fitted; limited.config.max_outside_fraction = 0.1;
    assert(!alc::estimate_impact(response_fixture(), {{0.1}, 0.1}, limited).within_validated_domain);
    auto invalid = fitted; invalid.upper_margin.reset();
    rejects([&] { alc::estimate_impact(response_fixture(), {{0.1}, 0}, invalid); });
    const auto no_outside = alc::calibrate({context_fixture(0.25, 0), context_fixture(0.5, 0)}, calibration, validation, config);
    assert(!alc::estimate_impact(response_fixture(), {{0.25}, 0.01}, no_outside).within_validated_domain);
    auto flat_validation = std::vector<alc::calibration_context>(3, context_fixture(0.25, 0.01));
    assert(!alc::calibrate(fitting, calibration, flat_validation, config).ranking_valid);

    const auto projected = alc::project_error({{1, 0, 0}, {0, 1, 0}}, std::vector<float>{2, -3, 4});
    assert(projected.coefficients == std::vector<double>({2, -3}) && projected.outside_squared == 16);
    rejects([&] { alc::project_error({{1, 0}, {1, 0}}, std::vector<double>{1, 2}); });

    auto robust_fitting = fitting;
    robust_fitting.insert(robust_fitting.end(), fitting.begin(), fitting.end());
    robust_fitting.push_back(context_fixture(0.25, 0.04, 100));
    config.target_upper_coverage = 0.8;
    const auto robust = alc::calibrate(robust_fitting, calibration, validation, config);
    assert(std::abs(robust.response_scale - 2) < 1e-10 && std::abs(robust.outside_scale - 3) < 1e-10);

    alc::measurement_config measurement;
    measurement.scales = {0.01, 0.1, 0.25};
    measurement.max_evaluations = 14;
    size_t calls = 0;
    auto run = [&](const std::vector<float> & state) { ++calls; return std::vector<float>{state[0], state[1], 0}; };
    const auto profile = alc::measure_profile(run, "measurement", {1, 1, 1}, {{1, 0, 0}, {0, 1, 0}}, measurement);
    assert(calls == 14 && profile.curves.size() == 2);
    const double delta = std::sqrt(3.0) * 0.1;
    const double partition = std::log(2 * std::exp(1.0) + 1);
    const double shifted_partition = std::log(std::exp(double(float(1 + delta))) + std::exp(1.0) + 1);
    const double expected = shifted_partition - partition - std::exp(1.0 - partition) * (double(float(1 + delta)) - 1);
    assert(std::abs(profile.curves[0].positive_kl[1] - expected) < 1e-10);
    calls = 0;
    auto trajectory = [&](const std::vector<float> & state) {
        ++calls;
        return std::vector<std::vector<float>>{{state[0], state[1], 0}, {2*state[0], -state[1]}};
    };
    const auto frames = alc::measure_profiles(trajectory, 2, "measurement", {1,1,1}, {{1,0,0},{0,1,0}}, measurement);
    assert(calls == 14 && frames.size() == 2);
    assert(frames[0].curves[0].positive_kl == profile.curves[0].positive_kl);
    const auto second = alc::measure_profile([](const std::vector<float> & state) {
        return std::vector<float>{2*state[0], -state[1]};
    }, "measurement", {1,1,1}, {{1,0,0},{0,1,0}}, measurement);
    assert(frames[1].curves[0].positive_kl == second.curves[0].positive_kl);
    assert(frames[1].curves[0].positive_kl != frames[0].curves[0].positive_kl);
    calls = 0;
    rejects([&] { alc::measure_profiles(trajectory, 5, "measurement", {1,1,1}, {{1,0,0}}, measurement); });
    assert(calls == 0);
    rejects([&] { alc::measure_profiles(trajectory, 1, "measurement", {1,1,1}, {{1,0,0}}, measurement); });
    bool changed_frame = false;
    calls = 0;
    try {
        alc::measure_profiles([&](const std::vector<float> & state) {
            auto frames = trajectory(state);
            if (calls == 14) frames[1][0] += 1;
            return frames;
        }, 2, "measurement", {1,1,1}, {{1,0,0},{0,1,0}}, measurement);
    } catch (const std::runtime_error &) { changed_frame = true; }
    assert(changed_frame);
    measurement.max_evaluations = 13; calls = 0;
    rejects([&] { alc::measure_profile(run, "measurement", {1, 1, 1}, {{1, 0, 0}, {0, 1, 0}}, measurement); });
    assert(calls == 0);
    measurement.max_evaluations = 14; measurement.scales = {0.1, 0.1};
    rejects([&] { alc::measure_profile(run, "measurement", {1, 1, 1}, {{1, 0, 0}, {0, 1, 0}}, measurement); });
    assert(calls == 0);
    measurement.scales = {1}; measurement.max_evaluations = 6;
    rejects([&] { alc::measure_profile(run, "measurement", {std::numeric_limits<float>::max(), 1, 1}, {{1, 0, 0}, {0, 1, 0}}, measurement); });
    measurement.scales = {0.01, 0.1, 0.25}; measurement.max_evaluations = 14; calls = 0;
    bool refused = false;
    try {
        alc::measure_profile([&](const std::vector<float> & state) {
            auto logits = run(state);
            if (calls == 14) logits[0] += 1;
            return logits;
        }, "measurement", {1, 1, 1}, {{1, 0, 0}, {0, 1, 0}}, measurement);
    } catch (const std::runtime_error &) { refused = true; }
    assert(refused);
}

int main() {
    test_calibration();
    const std::vector<float> a = {1000, 999, -1000}, shifted = {1007, 1006, -993};
    const auto same = alc::compare_logits(a, shifted, {0, 1});
    assert(same.kl < 1e-10 && same.top1_agreement && same.candidate_choice == 0);
    assert(same.max_abs == 7 && same.top10_overlap > 0.999);
    const auto changed = alc::compare_logits(a, {999, 1000, -1000}, {0, 1});
    assert(changed.kl > 0.4 && !changed.top1_agreement && changed.candidate_choice == 1);
    assert(changed.candidate_choice_mass > 0.999);
    bool refused = false;
    try { alc::compare_logits(a, {1, std::numeric_limits<float>::infinity(), 2}); }
    catch (const std::invalid_argument &) { refused = true; }
    assert(refused);
    refused = false;
    try { alc::compare_logits(a, a, {3}); } catch (const std::invalid_argument &) { refused = true; }
    assert(refused);
    refused = false;
    try { alc::require_replay_match(a, {999, 1000, -1000}); } catch (const std::runtime_error &) { refused = true; }
    assert(refused);
    alc::require_replay_match(a, a);
    const std::vector<std::vector<double>> derivatives = {{1, -1, 0}, {3, 3, 3}};
    const auto fisher = alc::distribution_gram(a, derivatives, true);
    const auto logit = alc::distribution_gram(a, derivatives, false);
    assert(fisher[0][0] > 0 && std::abs(fisher[1][1]) < 1e-20 && std::abs(fisher[0][1]) < 1e-15);
    assert(logit[1][1] == 27 && fisher[0][1] == fisher[1][0]);
    const auto invariant = alc::distribution_gram(shifted, derivatives, true);
    assert(std::abs(invariant[0][0] - fisher[0][0]) < 1e-12);
    const double epsilon = 1e-2;
    const std::vector<float> near = {float(a[0] + epsilon), float(a[1] - epsilon), a[2]};
    assert(std::abs(alc::compare_logits(a, near).kl / (0.5 * epsilon * epsilon * fisher[0][0]) - 1) < 0.02);
    refused = false;
    try { alc::distribution_gram(a, {{1, 2}}, true); } catch (const std::invalid_argument &) { refused = true; }
    assert(refused);
}
