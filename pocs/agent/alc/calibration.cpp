#include "functional-calibration.h"
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using json = nlohmann::ordered_json;

static json optional_json(const std::optional<double> & value) {
    return value ? json(*value) : json(nullptr);
}

static void write_json(const char * path, const json & value) {
    std::ofstream stream(path);
    stream << value.dump(2) << '\n';
    stream.close();
    if (!stream) throw std::runtime_error("calibration output write failed");
}

static std::vector<alc::calibration_context> contexts(const json & rows) {
    if (!rows.is_array() || rows.size() > 4096) throw std::invalid_argument("invalid calibration partition");
    std::vector<alc::calibration_context> result;
    for (const auto & row : rows) {
        alc::calibration_context context;
        const auto & profile = row.at("profile");
        context.profile.key = profile.at("key").get<std::string>();
        context.profile.state_norm = profile.at("state_norm").get<double>();
        const auto & curves = profile.at("curves");
        if (!curves.is_array() || curves.size() > 64) throw std::invalid_argument("response curve budget exceeded");
        for (const auto & curve : curves) {
            for (const char * name : {"amplitudes", "positive_kl", "negative_kl"}) {
                if (!curve.at(name).is_array() || curve.at(name).size() > 64) throw std::invalid_argument("response amplitude budget exceeded");
            }
            context.profile.curves.push_back({curve.at("amplitudes").get<std::vector<double>>(),
                curve.at("positive_kl").get<std::vector<double>>(), curve.at("negative_kl").get<std::vector<double>>()});
        }
        const auto & errors = row.at("errors");
        if (!errors.is_array() || errors.size() > 128) throw std::invalid_argument("observed error budget exceeded");
        for (const auto & error : errors) {
            if (!error.at("coefficients").is_array() || error.at("coefficients").size() > 64) throw std::invalid_argument("error coefficient budget exceeded");
            context.errors.push_back({{error.at("coefficients").get<std::vector<double>>(), error.at("outside_squared").get<double>()},
                error.at("actual_kl").get<double>()});
        }
        result.push_back(std::move(context));
    }
    return result;
}

int main(int argc, char ** argv) {
    try {
        if (argc != 3) throw std::invalid_argument("usage: llama-alc-calibrate INPUT.json OUTPUT.json");
        if (std::filesystem::weakly_canonical(argv[1]) == std::filesystem::weakly_canonical(argv[2]) ||
                (std::filesystem::exists(argv[2]) && std::filesystem::equivalent(argv[1], argv[2]))) {
            throw std::invalid_argument("calibration output must differ from input");
        }
        std::ifstream input(argv[1], std::ios::binary | std::ios::ate);
        const auto bytes = input.tellg();
        if (!input || bytes < 0 || bytes > 16 * 1024 * 1024) throw std::invalid_argument("calibration input exceeds 16 MiB budget");
        input.seekg(0);
        const auto document = json::parse(input);
        if (document.at("schema") == "alc-scale-discovery-input.v1") {
            const auto & settings = document.at("config");
            alc::scale_discovery_config config;
            config.count = settings.at("count").get<size_t>();
            config.expansion = settings.at("expansion").get<double>();
            config.minimum = settings.at("minimum").get<double>();
            config.maximum = settings.at("maximum").get<double>();
            const auto & rows = document.at("observations");
            if (!rows.is_array() || rows.size() > 4096 * 128) throw std::invalid_argument("invalid discovery observation budget");
            std::vector<alc::error_norm_observation> observations;
            for (const auto & row : rows) observations.push_back({row.at("state_norm").get<double>(), row.at("error_norm").get<double>()});
            write_json(argv[2], {{"schema", "alc-scale-discovery.v1"}, {"scales", alc::discover_scales(observations, config)}});
            return 0;
        }
        if (document.at("schema") != "alc-functional-calibration-input.v1") throw std::invalid_argument("unsupported calibration schema");
        const auto & settings = document.at("config");
        alc::calibration_config config;
        config.max_relative_error = settings.at("max_relative_error").get<double>();
        config.max_outside_fraction = settings.at("max_outside_fraction").get<double>();
        config.target_upper_coverage = settings.at("target_upper_coverage").get<double>();
        config.minimum_context_coverage = settings.at("minimum_context_coverage").get<double>();
        config.minimum_rank_correlation = settings.at("minimum_rank_correlation").get<double>();
        config.minimum_validation_contexts = settings.at("minimum_validation_contexts").get<size_t>();
        config.max_fit_observations = settings.value("max_fit_observations", config.max_fit_observations);
        const auto fitting = contexts(document.at("fitting"));
        const auto calibration = contexts(document.at("calibration"));
        const auto validation = contexts(document.at("validation"));
        const auto fitted = alc::calibrate(fitting, calibration, validation, config);
        const auto & report = fitted.validation;
        json output = {{"schema", "alc-functional-calibration.v1"}, {"key", fitted.key}, {"rank", fitted.rank}, {"config", settings},
            {"response_scale", fitted.response_scale}, {"outside_scale", fitted.outside_scale},
            {"response_observed", fitted.response_observed}, {"outside_observed", fitted.outside_observed}, {"fitting_observations", fitted.fitting_observations},
            {"calibration_contexts", fitted.calibration_contexts}, {"upper_margin", optional_json(fitted.upper_margin)},
            {"ranking_valid", fitted.ranking_valid}, {"magnitude_valid", fitted.magnitude_valid},
            {"validation", {{"contexts", report.contexts}, {"eligible_contexts", report.eligible_contexts},
                {"observations", report.observations}, {"context_coverage", report.context_coverage},
                {"mae", optional_json(report.mae)}, {"rank_correlation", optional_json(report.rank_correlation)},
                {"upper_coverage", optional_json(report.upper_coverage)}}},
            {"production_eligible", false}, {"estimates", json::array()}};
        output["config"]["max_fit_observations"] = config.max_fit_observations;
        for (const auto & context : validation) {
            json values = json::array();
            for (const auto & observation : context.errors) {
                const auto estimate = alc::estimate_impact(context.profile, observation.error, fitted);
                values.push_back({{"within_validated_domain", estimate.within_validated_domain}, {"reason", estimate.reason},
                    {"relative_error", estimate.relative_error}, {"outside_fraction", estimate.outside_fraction},
                    {"ranking_score", optional_json(estimate.ranking_score)}, {"predicted_kl", optional_json(estimate.predicted_kl)},
                    {"upper_kl", optional_json(estimate.upper_kl)}});
            }
            output["estimates"].push_back(values);
        }
        write_json(argv[2], output);
        return 0;
    } catch (const std::exception & error) {
        std::cerr << "ALC calibration: " << error.what() << '\n';
        return 1;
    }
}
