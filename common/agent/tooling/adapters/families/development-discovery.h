#pragma once

// Read-only build-system orientation. Metadata candidates do not grant an
// execution route; host adapters and operation policy remain execution authority.
#include "agent/tooling/adapters/support/adapter-support.h"
#include "agent/tooling/adapters/support/development-availability.h"
#include <filesystem>
#include <algorithm>
#include <set>

inline common_tool_execution_result common_development_discover(const common_native_tool_bindings & bindings, size_t offset = 0, size_t limit = 16) {
    using json = common_adapter_json;
    namespace fs = std::filesystem;
    std::error_code error;
    const auto root = fs::canonical(bindings.repository_root, error);
    if (error || bindings.repository_root.empty())
        return common_adapter_execution_failure("tool.development.discover.unavailable", "Source root unavailable", "Select an authorized project source.");
    std::vector<std::pair<std::string,std::string>> files;
    size_t scanned = 0;
    fs::recursive_directory_iterator it(root,fs::directory_options::none,error), end;
    for (; !error && it != end && scanned < 2048; it.increment(error)) {
        ++scanned;
        const auto name=it->path().filename().string();
        if (it->is_symlink(error)) { it.disable_recursion_pending(); continue; }
        if (it->is_directory(error)) {
            if (it.depth()>=4 || name==".git" || name=="node_modules" || name=="target" || name=="build" || name=="bin" || name=="obj") it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(error)) continue;
        const auto extension=it->path().extension().string();
        std::string system;
        if (name=="CMakeLists.txt" || name=="CMakePresets.json" || name=="CMakeUserPresets.json") system="cmake";
        else if(name=="Cargo.toml") system="cargo";
        else if(extension==".sln" || extension==".slnx" || extension==".csproj" || extension==".fsproj" || extension==".vbproj") system="dotnet";
        if(!system.empty()) files.emplace_back(fs::relative(it->path(),root).generic_string(),system);
    }
    std::sort(files.begin(),files.end());
    const size_t total = files.size();
    const size_t start = std::min(offset, total);
    const size_t count = std::min(std::min(limit, size_t(16)), total - start);
    files = std::vector<std::pair<std::string,std::string>>(files.begin()+start, files.begin()+start+count);
    json manifests = json::array();
    for (const auto & file : files) manifests.push_back({{"path",file.first},{"build_system",file.second},{"status","metadata_candidate"}});
    json proposals = json::array();
    for (const auto & file : files) {
        const auto name=fs::path(file.first).filename().string();
        if(name=="CMakePresets.json" || name=="CMakeUserPresets.json") continue;
        proposals.push_back({{"build_system",file.second},{"unit",file.first},
            {"operation","configure_build_test"},{"status","requires_execution_environment"},
            {"configuration_source","project_definition"}});
    }
    const auto build_availability = common_development_execution_availability(bindings, "development.build");
    const auto build_status = build_availability.at("status").get<std::string>();
    auto profiles = bindings.development_test_metadata;
    for (auto & profile : profiles) {
        profile["build_availability"] = build_availability;
        if (profile.value("kind", std::string{}) == "host_lifecycle_adapter") {
            profile["invocation"] = "development.build with unit and source_snapshot_ref runs configure, build and test";
            profile["test_availability"] = {{"tool", "development.test"}, {"status", "unsupported_for_lifecycle_adapter"}};
        } else profile["test_availability"] = common_development_execution_availability(bindings, "development.test");
    }
    for (auto & candidate : proposals) {
        candidate["available_adapters"]=json::array();
        candidate["configured_adapters"]=json::array();
        candidate["execution_availability"] = build_availability;
        for (const auto & route : bindings.development_test_metadata)
            if (route.value("kind",std::string{})=="host_lifecycle_adapter" && route.value("build_system",std::string{})==candidate["build_system"])
                candidate["configured_adapters"].push_back(route.at("target"));
        if (build_status == "allowed" || build_status == "approval_required")
            candidate["available_adapters"] = candidate["configured_adapters"];
        candidate["adapter_selection"] = candidate["available_adapters"].size()==1 ? "unique" :
            candidate["available_adapters"].empty() ? "unavailable" : "requires_choice";
        if(candidate["available_adapters"].size()==1) {
            candidate["target"]=candidate["available_adapters"][0];
            candidate["execution_binding"]={{"unit",candidate["unit"]},{"target",candidate["target"]}};
            candidate["binding_guidance"]="Host-resolved unique compatible adapter. Use execution_binding with the selected source snapshot; configuration remains a task/project choice.";
        }
        if (!candidate["available_adapters"].empty()) candidate["status"]="adapter_available";
        else if (!candidate["configured_adapters"].empty()) candidate["status"]="adapter_unavailable";
        candidate["summary"] = candidate["configured_adapters"].empty()
            ? "No compatible lifecycle adapter is configured."
            : "Lifecycle execution: " + build_status + ". Use development.build with the manifest unit and source snapshot.";
    }
    json guidance={{"configuration_choices",json::array({"Debug","Release"})},
        {"configuration_choices_complete",false},
        {"requirements",json::array({"Source snapshot","Compatible host lifecycle adapter","Per-run unit and configuration or project preset"})}};
    json debug={{"adapters",json::array()},{"readiness","unavailable"}};
    if(bindings.debug_command) {
        const auto result=bindings.debug_command("debug.capabilities","{}");
        if(result.ok) debug=json::parse(result.output);
    }
    return common_adapter_success_json({{"schema","development-inventory.v1"},
        {"page",{{"offset",start},{"returned",count},{"observed_total",total},{"next_offset",start+count<total ? json(start+count) : json(nullptr)},{"scan_complete",!error && it==end}}},
        {"guidance",guidance},{"debug",debug},{"lifecycle_candidates",proposals},{"manifests",manifests},{"execution_profiles",profiles},
        {"complete",false},{"truncated",bool(error) || it != end || start+count<total},
        {"coverage",{{"manifests",{{"complete",false},{"scope","bounded_source_scan"}}},
            {"execution_profiles",{{"complete",true},{"scope","configured_routes_for_selected_source_and_caller"}}},
            {"execution_environment",{{"complete",false},{"status","not_checked"},{"reason","Read-only discovery does not execute or probe toolchains"}}}}},
        {"limitations",json::array({"At most 2048 entries and five directory levels. Symlinks and common generated directories are excluded.",
            "Metadata presence does not establish concrete build targets or test coverage. Read manifests with repository.read.",
            "Execution profiles are source-scoped host routes; discovery does not authorize or execute commands."})}});
}
