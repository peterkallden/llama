#pragma once

// Project specifications select trusted adapters. Host policy owns execution.
#include "sandbox-host-config.h"
#include "hash/hash.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace common_development_spec {
using json = nlohmann::ordered_json;

inline bool snapshot_matches(const json & snapshot, const json & spec) {
    if (!snapshot.is_object() || !snapshot.contains("files") || !snapshot["files"].is_array()) return false;
    for (const auto & file : snapshot["files"]) {
        if (file.value("path", std::string{}) == spec.at("unit") &&
                file.value("sha256", std::string{}) == spec.at("manifest_sha256")) return true;
    }
    return false;
}

inline bool valid_identifier(const std::string & text) {
    return !text.empty() && text.size() <= 128 &&
        text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos;
}

inline json validate(const json & value) {
    if (!value.is_object() || value.size() != 5) {
        throw std::runtime_error("Development specification requires id, adapter_profile, system, unit and configuration");
    }
    const auto id = value.at("id").get<std::string>();
    const auto adapter = value.at("adapter_profile").get<std::string>();
    const auto system = value.at("system").get<std::string>();
    const auto unit = value.at("unit").get<std::string>();
    const auto configuration = value.at("configuration").get<std::string>();
    const std::filesystem::path path(unit);
    if (!valid_identifier(id) || !valid_identifier(adapter) ||
            (system != "cmake" && system != "cargo" && system != "dotnet") ||
            (configuration != "Debug" && configuration != "Release") ||
            unit.empty() || unit.size() > 512 || unit.find_first_of("\r\n") != std::string::npos ||
            unit.find('\0') != std::string::npos || path.is_absolute() ||
            path.lexically_normal().generic_string() != unit || *path.begin() == "..") {
        throw std::runtime_error("Invalid development specification");
    }
    const auto name = path.filename().string();
    const auto extension = path.extension().string();
    if ((system == "cmake" && name != "CMakeLists.txt") ||
            (system == "cargo" && name != "Cargo.toml") ||
            (system == "dotnet" && extension != ".sln" && extension != ".slnx" && extension != ".csproj" &&
                extension != ".fsproj" && extension != ".vbproj")) {
        throw std::runtime_error("Unit manifest does not match the adapter");
    }
    return value;
}

inline std::string manifest_hash(const std::string & root, const std::string & unit) {
    namespace fs = std::filesystem;
    const auto base = fs::canonical(root);
    const auto path = fs::canonical(base / unit);
    const auto relative = path.lexically_relative(base);
    if (relative.empty() || *relative.begin() == ".." || !fs::is_regular_file(path) || fs::file_size(path) > 1024 * 1024) {
        throw std::runtime_error("Unit manifest is outside the source or exceeds 1 MiB");
    }
    std::ifstream file(path, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(file)), {});
    if (!file || file.bad()) throw std::runtime_error("Cannot read unit manifest");
    return "sha256:" + hash_sha256_hex(bytes.data(), bytes.size());
}

inline common_agent_development_target_profile resolve(const json & spec,
        const std::map<std::string, common_agent_development_target_profile> & host) {
    auto input = spec;
    input.erase("manifest_sha256");
    validate(input);
    if (host.count(spec.at("id").get<std::string>())) {
        throw std::runtime_error("Project profile identity conflicts with a host profile");
    }
    const auto found = host.find(spec.at("adapter_profile").get<std::string>());
    if (found == host.end()) throw std::runtime_error("Host adapter profile is unavailable");
    auto profile = found->second;
    if (common_agent_development_adapter_system(profile) != spec.at("system")) {
        throw std::runtime_error("Host profile is not a compatible lifecycle adapter");
    }
    profile.build_arguments.insert(profile.build_arguments.end(), {"--unit", spec.at("unit").get<std::string>(),
        "--configuration", spec.at("configuration").get<std::string>()});
    profile.configurations.clear();
    profile.test_filters.clear();
    profile.test_program.clear();
    profile.test_arguments.clear();
    profile.source_paths = {spec.at("unit").get<std::string>()};
    return profile;
}
}
