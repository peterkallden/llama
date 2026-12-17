#include "functional-calibration.h"
#include "functional-metrics.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace alc {
namespace {

constexpr size_t max_width = 65536;
constexpr size_t max_rank = 64;
constexpr size_t max_scales = 64;
constexpr size_t max_contexts = 4096;
constexpr size_t max_errors = 128;

double nonnegative(double value) {
    if (!std::isfinite(value) || value < 0) throw std::invalid_argument("invalid nonnegative calibration value");
    return value;
}

double squared_norm(const std::vector<double> & v) {
    double result = 0;
    for (double value : v) {
        if (!std::isfinite(value)) throw std::invalid_argument("non-finite calibration vector");
        result += value * value;
    }
    return nonnegative(result);
}

void validate_basis(const std::vector<std::vector<double>> & basis, size_t width) {
    if (!width || width > max_width || basis.empty() || basis.size() > max_rank || basis.size() > width) {
        throw std::invalid_argument("invalid calibration basis dimensions");
    }
    for (const auto & v : basis) {
        if (v.size() != width) throw std::invalid_argument("calibration basis width mismatch");
        squared_norm(v);
    }
    for (size_t i = 0; i < basis.size(); ++i) for (size_t j = 0; j <= i; ++j) {
        const double dot = std::inner_product(basis[i].begin(), basis[i].end(), basis[j].begin(), 0.0);
        if (std::abs(dot - (i == j ? 1.0 : 0.0)) > 1e-6) throw std::invalid_argument("calibration basis is not orthonormal");
    }
}

void validate_profile(const response_profile & p) {
    if (p.key.empty() || p.key.size() > 4096 || !std::isfinite(p.state_norm) || p.state_norm <= 0 ||
            p.curves.empty() || p.curves.size() > max_rank) throw std::invalid_argument("invalid response profile");
    for (const auto & c : p.curves) {
        if (c.amplitudes.empty() || c.amplitudes.size() > max_scales ||
                c.positive_kl.size() != c.amplitudes.size() || c.negative_kl.size() != c.amplitudes.size()) {
            throw std::invalid_argument("invalid response curve dimensions");
        }
        double previous = 0, previous_squared = 0;
        for (size_t i = 0; i < c.amplitudes.size(); ++i) {
            const double squared = c.amplitudes[i] * c.amplitudes[i];
            if (!std::isfinite(c.amplitudes[i]) || c.amplitudes[i] <= previous ||
                    !std::isfinite(squared) || squared <= previous_squared) throw std::invalid_argument("invalid response amplitudes");
            previous = c.amplitudes[i];
            previous_squared = squared;
            nonnegative(c.positive_kl[i]);
            nonnegative(c.negative_kl[i]);
        }
    }
}

void validate_config(const calibration_config & c) {
    if (!std::isfinite(c.max_relative_error) || c.max_relative_error <= 0 ||
            !std::isfinite(c.max_outside_fraction) || c.max_outside_fraction < 0 || c.max_outside_fraction > 1 ||
            !std::isfinite(c.target_upper_coverage) || c.target_upper_coverage <= 0 || c.target_upper_coverage >= 1 ||
            !std::isfinite(c.minimum_context_coverage) || c.minimum_context_coverage <= 0 || c.minimum_context_coverage > 1 ||
            !std::isfinite(c.minimum_rank_correlation) || c.minimum_rank_correlation < -1 || c.minimum_rank_correlation > 1 ||
            !c.minimum_validation_contexts || c.minimum_validation_contexts > max_contexts ||
            !c.max_fit_observations || c.max_fit_observations > 256) throw std::invalid_argument("invalid calibration configuration");
}

struct features {
    double response = 0;
    double outside = 0;
    double relative_error = 0;
    double outside_fraction = 0;
    std::string reason;
};

features extract(const response_profile & p, const projected_error & e, const functional_calibration & c) {
    validate_profile(p);
    if (e.coefficients.size() != p.curves.size()) throw std::invalid_argument("projected error rank mismatch");
    features f;
    f.outside = nonnegative(e.outside_squared);
    const double squared = nonnegative(squared_norm(e.coefficients) + f.outside);
    f.relative_error = std::sqrt(squared) / p.state_norm;
    f.outside_fraction = squared > 0 ? f.outside / squared : 0;
    if (p.key != c.key || p.curves.size() != c.rank) f.reason = "execution or basis protocol mismatch";
    else if (!std::isfinite(f.relative_error) || f.relative_error > c.config.max_relative_error) f.reason = "relative error outside calibrated domain";
    else if (f.outside_fraction > c.config.max_outside_fraction) f.reason = "outside-span fraction outside calibrated domain";
    if (!f.reason.empty()) return f;
    for (size_t i = 0; i < e.coefficients.size(); ++i) {
        const auto & curve = p.curves[i];
        const auto & y = e.coefficients[i] >= 0 ? curve.positive_kl : curve.negative_kl;
        const double amplitude = std::abs(e.coefficients[i]);
        if (amplitude > curve.amplitudes.back()) {
            f.reason = "error component exceeds measured response curve";
            return f;
        }
        if (amplitude == 0) continue;
        const size_t j = std::lower_bound(curve.amplitudes.begin(), curve.amplitudes.end(), amplitude) - curve.amplitudes.begin();
        const double left = j ? curve.amplitudes[j - 1] : 0;
        const double value = j ? y[j - 1] : 0;
        const double weight = (amplitude * amplitude - left * left) /
                (curve.amplitudes[j] * curve.amplitudes[j] - left * left);
        f.response += value + weight * (y[j] - value);
    }
    nonnegative(f.response);
    return f;
}

struct fitting_row { double response, outside, actual; };

double median_ratio(const std::vector<fitting_row> & rows, bool outside) {
    std::vector<std::pair<double, double>> values;
    double total = 0;
    for (const auto & r : rows) {
        const double x = outside ? r.outside : r.response;
        if (x > 0) {
            const double ratio = nonnegative(r.actual / x);
            values.emplace_back(ratio, x);
            total += x;
        }
    }
    if (values.empty()) return 0;
    std::sort(values.begin(), values.end());
    double weight = 0;
    for (const auto & v : values) {
        weight += v.second;
        if (weight >= total / 2) return v.first;
    }
    return values.back().first;
}

std::pair<double, double> fit_l1(std::vector<fitting_row> rows) {
    double response_max = 0, outside_max = 0;
    for (const auto & r : rows) {
        response_max = std::max(response_max, r.response);
        outside_max = std::max(outside_max, r.outside);
    }
    for (auto & r : rows) {
        r.response = response_max ? r.response / response_max : 0;
        r.outside = outside_max ? r.outside / outside_max : 0;
    }
    double best = std::numeric_limits<double>::infinity(), a = 0, b = 0;
    auto consider = [&](double ca, double cb) {
        if (!std::isfinite(ca) || !std::isfinite(cb) || ca < 0 || cb < 0) return;
        double loss = 0;
        for (const auto & r : rows) loss += std::abs(ca * r.response + cb * r.outside - r.actual);
        if (std::isfinite(loss) && loss < best) { best = loss; a = ca; b = cb; }
    };
    consider(0, 0);
    consider(median_ratio(rows, false), 0);
    consider(0, median_ratio(rows, true));
    // A two-variable piecewise-linear convex objective attains a minimum on an axis or residual-line intersection.
    for (size_t i = 0; i < rows.size(); ++i) for (size_t j = 0; j < i; ++j) {
        const auto & x = rows[i]; const auto & y = rows[j];
        const double determinant = x.response * y.outside - y.response * x.outside;
        if (std::abs(determinant) <= 1e-12) continue;
        consider((x.actual * y.outside - y.actual * x.outside) / determinant,
                 (x.response * y.actual - y.response * x.actual) / determinant);
    }
    if (!std::isfinite(best)) throw std::invalid_argument("calibration fitting loss overflow");
    return {response_max ? nonnegative(a / response_max) : 0, outside_max ? nonnegative(b / outside_max) : 0};
}

std::optional<double> spearman(const std::vector<double> & a, const std::vector<double> & b) {
    auto ranks = [](const std::vector<double> & v) {
        std::vector<size_t> order(v.size());
        std::iota(order.begin(), order.end(), 0);
        std::stable_sort(order.begin(), order.end(), [&](size_t i, size_t j) { return v[i] < v[j]; });
        std::vector<double> result(v.size());
        for (size_t i = 0; i < order.size();) {
            size_t j = i + 1;
            while (j < order.size() && v[order[j]] == v[order[i]]) ++j;
            for (size_t k = i; k < j; ++k) result[order[k]] = (double(i) + double(j) - 1) / 2;
            i = j;
        }
        return result;
    };
    if (a.size() < 2) return std::nullopt;
    const auto ar = ranks(a), br = ranks(b);
    const double center = (double(a.size()) - 1) / 2;
    double ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double x = ar[i] - center, y = br[i] - center;
        ab += x * y; aa += x * x; bb += y * y;
    }
    if (aa == 0 || bb == 0) return std::nullopt;
    return std::clamp(ab / (std::sqrt(aa) * std::sqrt(bb)), -1.0, 1.0);
}

void validate_contexts(const std::vector<calibration_context> & contexts) {
    if (contexts.size() > max_contexts) throw std::invalid_argument("calibration context budget exceeded");
    for (const auto & c : contexts) {
        validate_profile(c.profile);
        if (c.errors.empty() || c.errors.size() > max_errors) throw std::invalid_argument("invalid context error count");
        for (const auto & e : c.errors) nonnegative(e.actual_kl);
    }
}

std::optional<std::vector<std::pair<double, double>>> predict_context(const calibration_context & context,
        const functional_calibration & c) {
    std::vector<std::pair<double, double>> rows;
    for (const auto & observation : context.errors) {
        const auto f = extract(context.profile, observation.error, c);
        if (!f.reason.empty() || (!c.outside_observed && f.outside > 0) || (!c.response_observed && f.response > 0)) return std::nullopt;
        rows.emplace_back(nonnegative(c.response_scale * f.response + c.outside_scale * f.outside), observation.actual_kl);
    }
    return rows;
}

} // namespace

std::vector<double> discover_scales(const std::vector<error_norm_observation> & observations,
        const scale_discovery_config & config) {
    if (observations.empty() || observations.size() > max_contexts * max_errors || config.count < 2 || config.count > max_scales ||
            !std::isfinite(config.expansion) || config.expansion <= 1 ||
            !std::isfinite(config.minimum) || !std::isfinite(config.maximum) || config.minimum <= 0 || config.minimum >= config.maximum) {
        throw std::invalid_argument("invalid scale discovery configuration");
    }
    double minimum = std::numeric_limits<double>::infinity(), maximum = 0;
    for (const auto & observation : observations) {
        if (!std::isfinite(observation.state_norm) || observation.state_norm <= 0) throw std::invalid_argument("invalid discovery state norm");
        const double ratio = nonnegative(nonnegative(observation.error_norm) / observation.state_norm);
        if (ratio > 0) minimum = std::min(minimum, ratio);
        maximum = std::max(maximum, ratio);
    }
    if (maximum == 0) throw std::invalid_argument("no nonzero discovery errors");
    const double lower = std::max(config.minimum, minimum / config.expansion);
    const double upper = std::min(config.maximum, maximum * config.expansion);
    if (lower >= upper) throw std::invalid_argument("discovery errors outside configured scale limits");
    std::vector<double> result(config.count);
    for (size_t i = 0; i < result.size(); ++i) {
        const double fraction = double(i) / (result.size() - 1);
        result[i] = std::exp((1 - fraction) * std::log(lower) + fraction * std::log(upper));
    }
    result.front() = lower; result.back() = upper;
    return result;
}

projected_error project_error(const std::vector<std::vector<double>> & basis, const std::vector<float> & error) {
    return project_error(basis, std::vector<double>(error.begin(), error.end()));
}

projected_error project_error(const std::vector<std::vector<double>> & basis, const std::vector<double> & error) {
    validate_basis(basis, error.size());
    std::vector<double> residual(error.begin(), error.end());
    squared_norm(residual);
    projected_error result;
    for (const auto & v : basis) result.coefficients.push_back(std::inner_product(v.begin(), v.end(), error.begin(), 0.0));
    for (size_t i = 0; i < basis.size(); ++i) for (size_t j = 0; j < residual.size(); ++j) residual[j] -= result.coefficients[i] * basis[i][j];
    result.outside_squared = squared_norm(residual);
    return result;
}

std::vector<response_profile> measure_profiles(const trajectory_runner & run, size_t frames, const std::string & key,
        const std::vector<float> & state, const std::vector<std::vector<double>> & basis,
        const measurement_config & config) {
    validate_basis(basis, state.size());
    if (!run || frames < 1 || frames > 4 || config.scales.empty() || config.scales.size() > max_scales ||
            2 + 2 * basis.size() * config.scales.size() > config.max_evaluations ||
            !std::isfinite(config.max_center_relative) || config.max_center_relative < 0 ||
            !std::isfinite(config.max_radius_relative_error) || config.max_radius_relative_error < 0) {
        throw std::invalid_argument("invalid response measurement budget or tolerances");
    }
    response_profile profile;
    profile.key = key;
    profile.state_norm = std::sqrt(squared_norm(std::vector<double>(state.begin(), state.end())));
    profile.curves.resize(basis.size());
    for (auto & curve : profile.curves) {
        for (double scale : config.scales) curve.amplitudes.push_back(scale * profile.state_norm);
        curve.positive_kl.resize(config.scales.size());
        curve.negative_kl.resize(config.scales.size());
    }
    validate_profile(profile);
    const auto reference = run(state);
    auto validate_frames = [&](const std::vector<std::vector<float>> & values) {
        if (values.size() != frames) throw std::invalid_argument("response frame count mismatch");
        for (const auto & frame : values) log_partition(frame);
    };
    validate_frames(reference);
    std::vector<response_profile> profiles(frames, profile);
    for (size_t i = 0; i < basis.size(); ++i) {
        auto & curve = profile.curves[i];
        for (size_t j = 0; j < config.scales.size(); ++j) {
            const double requested = curve.amplitudes[j];
            std::vector<float> plus(state.size()), minus(state.size());
            double displacement = 0, center = 0;
            for (size_t k = 0; k < state.size(); ++k) {
                const double positive = state[k] + requested * basis[i][k];
                const double negative = state[k] - requested * basis[i][k];
                if (!std::isfinite(positive) || !std::isfinite(negative) ||
                        std::abs(positive) > std::numeric_limits<float>::max() ||
                        std::abs(negative) > std::numeric_limits<float>::max()) {
                    throw std::invalid_argument("response perturbation exceeds float32 range");
                }
                plus[k] = float(positive);
                minus[k] = float(negative);
                const double half = (double(plus[k]) - minus[k]) / 2;
                const double offset = (double(plus[k]) + minus[k]) / 2 - state[k];
                displacement += half * half; center += offset * offset;
            }
            const double actual = std::sqrt(nonnegative(displacement));
            if (actual == 0 || !std::isfinite(center) ||
                    std::sqrt(center) > config.max_center_relative * actual ||
                    std::abs(actual - requested) > config.max_radius_relative_error * requested) {
                throw std::invalid_argument("unresolvable or asymmetric applied perturbation");
            }
            curve.amplitudes[j] = actual;
            const auto positive = run(plus), negative = run(minus);
            validate_frames(positive); validate_frames(negative);
            for (size_t frame = 0; frame < frames; ++frame) {
                auto & target = profiles[frame].curves[i];
                target.amplitudes[j] = actual;
                target.positive_kl[j] = compare_logits(reference[frame], positive[frame]).kl;
                target.negative_kl[j] = compare_logits(reference[frame], negative[frame]).kl;
            }
        }
    }
    if (run(state) != reference) throw std::runtime_error("response reference replay changed");
    for (const auto & result : profiles) validate_profile(result);
    return profiles;
}

response_profile measure_profile(const reference_runner & run, const std::string & key,
        const std::vector<float> & state, const std::vector<std::vector<double>> & basis,
        const measurement_config & config) {
    if (!run) throw std::invalid_argument("empty reference runner");
    return measure_profiles([&](const std::vector<float> & values) {
        return std::vector<std::vector<float>>{run(values)};
    }, 1, key, state, basis, config).front();
}

functional_calibration calibrate(const std::vector<calibration_context> & fitting,
        const std::vector<calibration_context> & calibration,
        const std::vector<calibration_context> & validation, const calibration_config & config) {
    validate_config(config);
    validate_contexts(fitting); validate_contexts(calibration); validate_contexts(validation);
    if (fitting.empty()) throw std::invalid_argument("empty calibration fitting partition");
    functional_calibration result;
    result.key = fitting.front().profile.key;
    result.rank = fitting.front().profile.curves.size();
    result.config = config;
    std::vector<fitting_row> rows;
    for (const auto & context : fitting) for (const auto & observation : context.errors) {
        const auto f = extract(context.profile, observation.error, result);
        if (!f.reason.empty()) continue;
        if (rows.size() >= config.max_fit_observations) throw std::invalid_argument("calibration fitting budget exceeded");
        rows.push_back({f.response, f.outside, observation.actual_kl});
        result.response_observed = result.response_observed || f.response > 0;
        result.outside_observed = result.outside_observed || f.outside > 0;
    }
    if (rows.empty()) throw std::invalid_argument("no fitting observations inside calibration domain");
    const auto coefficients = fit_l1(rows);
    result.response_scale = coefficients.first; result.outside_scale = coefficients.second;
    result.fitting_observations = rows.size();
    std::vector<double> residuals;
    for (const auto & context : calibration) {
        const auto predicted = predict_context(context, result);
        if (!predicted) continue;
        double maximum = -std::numeric_limits<double>::infinity();
        for (const auto & row : *predicted) maximum = std::max(maximum, row.second - row.first);
        residuals.push_back(maximum);
    }
    result.calibration_contexts = residuals.size();
    // One score per context keeps correlated approximation errors in the same sampling unit.
    const size_t order = size_t(std::ceil((residuals.size() + 1) * config.target_upper_coverage));
    if (order && order <= residuals.size()) {
        std::sort(residuals.begin(), residuals.end());
        result.upper_margin = std::max(0.0, residuals[order - 1]);
    }
    auto & report = result.validation;
    report.contexts = validation.size();
    std::vector<double> predicted_values, actual_values;
    size_t upper_covered = 0;
    double absolute = 0;
    for (const auto & context : validation) {
        const auto predicted = predict_context(context, result);
        if (!predicted) continue;
        ++report.eligible_contexts;
        bool covered = true;
        for (const auto & row : *predicted) {
            predicted_values.push_back(row.first); actual_values.push_back(row.second);
            absolute = nonnegative(absolute + std::abs(row.first - row.second));
            const double upper = result.upper_margin ? nonnegative(row.first + *result.upper_margin) : 0;
            covered = covered && result.upper_margin && row.second <= upper;
        }
        if (covered) ++upper_covered;
    }
    report.observations = actual_values.size();
    report.context_coverage = validation.empty() ? 0 : double(report.eligible_contexts) / validation.size();
    if (!actual_values.empty()) {
        report.mae = absolute / actual_values.size();
        report.rank_correlation = spearman(predicted_values, actual_values);
    }
    if (result.upper_margin && report.eligible_contexts) report.upper_coverage = double(upper_covered) / report.eligible_contexts;
    const bool enough = report.eligible_contexts >= config.minimum_validation_contexts && report.context_coverage >= config.minimum_context_coverage;
    result.ranking_valid = enough && report.rank_correlation && *report.rank_correlation >= config.minimum_rank_correlation;
    result.magnitude_valid = enough && report.upper_coverage && *report.upper_coverage >= config.target_upper_coverage;
    return result;
}

impact_estimate estimate_impact(const response_profile & profile, const projected_error & error,
        const functional_calibration & calibration) {
    validate_config(calibration.config);
    nonnegative(calibration.response_scale); nonnegative(calibration.outside_scale);
    if (calibration.upper_margin) nonnegative(*calibration.upper_margin);
    if (calibration.magnitude_valid && !calibration.upper_margin) throw std::invalid_argument("validated magnitude requires a calibrated margin");
    const auto f = extract(profile, error, calibration);
    impact_estimate result;
    result.relative_error = f.relative_error; result.outside_fraction = f.outside_fraction;
    result.reason = f.reason;
    if (result.reason.empty() && !calibration.response_observed && f.response > 0) result.reason = "response feature absent from fitting data";
    if (result.reason.empty() && !calibration.outside_observed && f.outside > 0) result.reason = "outside-span component absent from fitting data";
    if (!result.reason.empty()) return result;
    const double prediction = nonnegative(calibration.response_scale * f.response + calibration.outside_scale * f.outside);
    result.within_validated_domain = calibration.ranking_valid || calibration.magnitude_valid;
    if (calibration.ranking_valid) result.ranking_score = prediction;
    if (calibration.magnitude_valid) {
        result.predicted_kl = prediction;
        result.upper_kl = nonnegative(prediction + calibration.upper_margin.value());
    }
    result.reason = calibration.magnitude_valid ? "magnitude validation passed" :
        calibration.ranking_valid ? "ranking only; magnitude validation not established" : "validation criteria not met";
    return result;
}

} // namespace alc
