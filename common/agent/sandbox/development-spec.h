#pragma once

// A project selects a trusted host adapter, never a program or argument vector.
// Specification approval does not grant execution permission.
#include "sandbox-host-config.h"
#include "hash/hash.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace common_development_spec {
using json = nlohmann::ordered_json;
inline json validate(const json & value) {
    if (!value.is_object() || value.size() != 5) throw std::runtime_error("Development specification requires id, adapter_profile, system, unit and configuration");
    const auto id=value.at("id").get<std::string>(), adapter=value.at("adapter_profile").get<std::string>();
    const auto system=value.at("system").get<std::string>(), unit=value.at("unit").get<std::string>();
    const auto configuration=value.at("configuration").get<std::string>();
    const auto safe_id=[](const std::string & text) { return !text.empty() && text.size()<=128 && text.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")==std::string::npos; };
    const std::filesystem::path path(unit);
    if (!safe_id(id) || !safe_id(adapter) || (system!="cmake" && system!="cargo" && system!="dotnet") ||
            (configuration!="Debug" && configuration!="Release") || unit.empty() || unit.size()>512 ||
            unit.find_first_of("\r\n")!=std::string::npos || unit.find('\0')!=std::string::npos || path.is_absolute() ||
            path.lexically_normal().generic_string()!=unit || *path.begin()=="..") throw std::runtime_error("Invalid development specification");
    const auto name=path.filename().string(), extension=path.extension().string();
    if ((system=="cmake" && name!="CMakeLists.txt") || (system=="cargo" && name!="Cargo.toml") ||
            (system=="dotnet" && extension!=".sln" && extension!=".slnx" && extension!=".csproj" && extension!=".fsproj" && extension!=".vbproj"))
        throw std::runtime_error("Unit manifest does not match the adapter");
    return value;
}
inline std::string manifest_hash(const std::string & root, const std::string & unit) {
    namespace fs=std::filesystem;
    const auto base=fs::canonical(root), path=fs::canonical(base/unit), relative=path.lexically_relative(base);
    if (relative.empty() || *relative.begin()==".." || !fs::is_regular_file(path) || fs::file_size(path)>1024*1024)
        throw std::runtime_error("Unit manifest is outside the source or exceeds 1 MiB");
    std::ifstream file(path,std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(file)),{});
    if (!file || file.bad()) throw std::runtime_error("Cannot read unit manifest");
    return "sha256:"+hash_sha256_hex(bytes.data(),bytes.size());
}
inline common_agent_development_target_profile resolve(const json & spec,
        const std::map<std::string,common_agent_development_target_profile> & host) {
    auto input=spec; input.erase("manifest_sha256"); validate(input);
    if(host.count(spec.at("id").get<std::string>())) throw std::runtime_error("Project profile identity conflicts with a host profile");
    auto found=host.find(spec.at("adapter_profile").get<std::string>());
    if(found==host.end()) throw std::runtime_error("Host adapter profile is unavailable");
    auto profile=found->second;
    const auto & args=profile.build_arguments;
    // Only opt-in lifecycle adapters accept project-owned parameters.
    if(args.size()!=7 || args[1]!="--system" || args[2]!=spec.at("system") ||
            args[3]!="--source" || args[4]!="/workspace/source" || args[5]!="--work" || args[6]!="/workspace/writable/lifecycle" ||
            std::filesystem::path(args[0]).filename()!="agent-development-lifecycle.py")
        throw std::runtime_error("Host profile is not a compatible lifecycle adapter");
    profile.build_arguments.insert(profile.build_arguments.end(),{"--unit",spec.at("unit").get<std::string>(),"--configuration",spec.at("configuration").get<std::string>()});
    profile.configurations.clear();profile.test_filters.clear();profile.test_program.clear();profile.test_arguments.clear();
    profile.source_paths={spec.at("unit").get<std::string>()};
    return profile;
}
}
