#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace alc {

struct response_curve {
    std::vector<double> amplitudes;
    std::vector<double> positive_kl;
    std::vector<double> negative_kl;
};

struct response_profile {
    // Opaque execution/basis protocol identity; the model adapter owns its meaning.
    std::string key;
    double state_norm = 0;
    std::vector<response_curve> curves;
};

struct projected_error {
    std::vector<double> coefficients;
    double outside_squared = 0;
};

struct observed_error {
    projected_error error;
    double actual_kl = 0;
};

struct calibration_context {
    response_profile profile;
    std::vector<observed_error> errors;
};

struct measurement_config {
    std::vector<double> scales;
    size_t max_evaluations = 0;
    double max_center_relative = 1e-3;
    double max_radius_relative_error = 1e-3;
};

struct error_norm_observation {
    double state_norm = 0;
    double error_norm = 0;
};

struct scale_discovery_config {
    size_t count = 5;
    double expansion = 1.5;
    double minimum = 0;
    double maximum = 0;
};

std::vector<double> discover_scales(const std::vector<error_norm_observation> & observations,
        const scale_discovery_config & config);

// Every call must restore the same checkpoint and replace the same boundary state.
using reference_runner = std::function<std::vector<float>(const std::vector<float> &)>;

// Frames are separate distributions, never a concatenated softmax. Count is caller bounded.
using trajectory_runner = std::function<std::vector<std::vector<float>>(const std::vector<float> &)>;
std::vector<response_profile> measure_profiles(const trajectory_runner & run, size_t frames,
        const std::string & key, const std::vector<float> & state,
        const std::vector<std::vector<double>> & basis, const measurement_config & config);

response_profile measure_profile(const reference_runner & run, const std::string & key,
        const std::vector<float> & state, const std::vector<std::vector<double>> & basis,
        const measurement_config & config);
projected_error project_error(const std::vector<std::vector<double>> & basis, const std::vector<float> & error);
projected_error project_error(const std::vector<std::vector<double>> & basis, const std::vector<double> & error);

struct calibration_config {
    double max_relative_error = 0;
    double max_outside_fraction = 0;
    double target_upper_coverage = 0.9;
    double minimum_context_coverage = 0.75;
    double minimum_rank_correlation = 0.5;
    size_t minimum_validation_contexts = 8;
    size_t max_fit_observations = 256;
};

struct calibration_validation {
    size_t contexts = 0;
    size_t eligible_contexts = 0;
    size_t observations = 0;
    double context_coverage = 0;
    std::optional<double> mae;
    std::optional<double> rank_correlation;
    std::optional<double> upper_coverage;
};

struct functional_calibration {
    std::string key;
    size_t rank = 0;
    calibration_config config;
    double response_scale = 0;
    double outside_scale = 0;
    bool response_observed = false;
    bool outside_observed = false;
    size_t fitting_observations = 0;
    size_t calibration_contexts = 0;
    std::optional<double> upper_margin;
    bool ranking_valid = false;
    bool magnitude_valid = false;
    calibration_validation validation;
};

struct impact_estimate {
    bool within_validated_domain = false;
    std::string reason;
    double relative_error = 0;
    double outside_fraction = 0;
    std::optional<double> ranking_score;
    std::optional<double> predicted_kl;
    std::optional<double> upper_kl;
};

// Partitions contain independent contexts; all errors from one context stay together.
functional_calibration calibrate(const std::vector<calibration_context> & fitting,
        const std::vector<calibration_context> & calibration,
        const std::vector<calibration_context> & validation, const calibration_config & config);
impact_estimate estimate_impact(const response_profile & profile, const projected_error & error,
        const functional_calibration & calibration);

} // namespace alc
