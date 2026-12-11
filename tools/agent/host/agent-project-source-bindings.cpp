#include "agent-sandbox-assembly.h"
#include "../diagnostics/agent-native-crash.h"
#include "agent/tooling/adapters/families/repository-adapters.h"
#include "agent-project-source-bindings.h"
#include "agent-project-sources.h"
#include "agent/sandbox/development-spec.h"
#include "agent-code-provider-bindings.h"
#include "hash/hash.h"
#include <algorithm>
#include <filesystem>
#include <condition_variable>
#include <deque>
#include <thread>
#include <map>
#include "common.h"
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {
using json = nlohmann::ordered_json;
std::string provider_key(const common_agent_scope & scope, const json & source, const json & profile,
        const agent_host_diagnostics_config & diagnostics) {
    return json::array({scope.namespace_id, scope.project_id, source.at("source_id"), source.at("root"), profile,
        diagnostics.clangd_executable, diagnostics.rust_analyzer_executable, diagnostics.csharp_ls_executable, diagnostics.semantic_request_timeout_ms}).dump();
}
void private_directory(const std::filesystem::path & path) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directory(path, ec);
    if (ec && ec != std::errc::file_exists) throw std::runtime_error("Cannot create the source index cache directory.");
    const auto status = fs::symlink_status(path, ec);
    if (ec || !fs::is_directory(status) || fs::is_symlink(status))
        throw std::runtime_error("Source index cache must be a real private directory.");
#ifndef _WIN32
    struct stat owner{};
    if (lstat(path.c_str(), &owner) || owner.st_uid != geteuid())
        throw std::runtime_error("Source index cache is not owned by the current user.");
#endif
    fs::permissions(path, fs::perms::owner_all, fs::perm_options::replace, ec);
    if (ec) throw std::runtime_error("Cannot protect the source index cache.");
}
std::string database_cache(const common_agent_scope & scope, const json & source, const json & profile,
        const agent_host_diagnostics_config & diagnostics) {
    namespace fs = std::filesystem;
    const auto key = provider_key(scope, source, profile, diagnostics);
    const auto parent = fs::absolute(fs_get_cache_directory());
    std::error_code ec;
    fs::create_directories(parent, ec);
    if (ec) throw std::runtime_error("Cannot create the source index cache parent.");
    const auto root = parent / "agent-source-index-v1";
    private_directory(root);
    const auto directory = root / hash_sha256_hex(key.data(), key.size());
    private_directory(directory);
    const auto database = directory / "compile_commands.json";
    const auto status = fs::symlink_status(database, ec);
    if (ec && ec != std::errc::no_such_file_or_directory) throw std::runtime_error("Cannot inspect the cached compilation database.");
    if (fs::is_symlink(status) || (fs::exists(status) && !fs::is_regular_file(status)))
        throw std::runtime_error("Cached compilation database must be a regular file, not a link.");
    return database.string();
}
class source_providers {
public:
    source_providers() : worker_([this] { work(); }) {}
    ~source_providers() { shutdown(); }
    void shutdown() {
        { std::lock_guard<std::mutex> lock(mutex_); stop_ = true; queue_.clear(); }
        ready_.notify_all();
        if (worker_.joinable()) worker_.join();
        providers_.clear();
    }
    std::shared_ptr<agent_lsp_code_provider> get(const common_agent_scope & scope, const json & source,
            const json & profile, const agent_host_diagnostics_config & diagnostics) {
        if ((diagnostics.semantic_backend != "clangd" && diagnostics.semantic_backend != "auto" && diagnostics.semantic_backend != "lsp") || profile.is_null()) return {};
        const auto backend = profile.value("server", std::string("clangd"));
        if (!agent_code_backend_enabled(backend)) return {};
        const auto approved = profile.at(backend == "clangd" ? "compile_commands" : "project_file").get<std::string>();
        std::error_code path_error;
        const auto current = std::filesystem::canonical(std::filesystem::u8path(approved), path_error);
        if (path_error || current.string() != approved || !std::filesystem::is_regular_file(current, path_error) || path_error)
            throw std::runtime_error("The approved analysis project input is unavailable or moved.");
        const auto key = provider_key(scope, source, profile, diagnostics);
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_) throw std::runtime_error("Source indexing is shutting down.");
        auto & entry = providers_[key];
        if (!entry) {
            if (providers_.size() > 128) { providers_.erase(key); throw std::runtime_error("Source provider capacity reached."); }
            const auto cache = backend == "clangd" ? database_cache(scope, source, profile, diagnostics) : std::string{};
            const auto preparation_cache = backend == "csharp-ls" ? database_cache(scope, source, profile, diagnostics) : cache;
            auto config = agent_code_provider_config(diagnostics, source.at("root").get<std::string>(), profile, preparation_cache);
            entry = agent_make_code_provider(std::move(config));
            queue_.push_back(entry);
            ready_.notify_one();
        }
        return entry;
    }
    void revoke(const common_agent_scope & scope, const std::string & source_id) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto it = providers_.begin(); it != providers_.end();) {
            const auto key = json::parse(it->first);
            if (key[0] == scope.namespace_id && key[1] == scope.project_id && key[2] == source_id) {
                queue_.erase(std::remove(queue_.begin(), queue_.end(), it->second), queue_.end());
                it = providers_.erase(it);
            } else ++it;
        }
    }
    void enqueue(const common_agent_scope & scope, const json & source, const agent_host_diagnostics_config & diagnostics) {
        for (const auto & profile : source.at("profiles")) get(scope, source, profile, diagnostics);
    }
    json status(const std::shared_ptr<agent_lsp_code_provider> & provider) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (std::find(queue_.begin(), queue_.end(), provider) != queue_.end()) return {{"state", "queued"}, {"index_coverage", "unknown"}};
            if (active_ == provider) return {{"state", "indexing"}, {"index_coverage", "unknown"}};
        }
        auto result = provider->status_snapshot();
        result["state"] = result.value("session", std::string{}) == "initialized" ? "available" : "error";
        return result;
    }

private:
    void work() {
        for (;;) {
            std::shared_ptr<agent_lsp_code_provider> provider;
            { std::unique_lock<std::mutex> lock(mutex_); ready_.wait(lock, [&] { return stop_ || !queue_.empty(); });
                if (stop_) return; provider = std::move(queue_.front()); queue_.pop_front(); active_ = provider; }
            // A bounded semantic request initializes the selected server. Its
            // status remains observational; a completed request is not coverage.
            provider->symbol(R"({"symbol":"__project_source_warmup__","max_results":1})");
            { std::lock_guard<std::mutex> lock(mutex_); active_.reset(); }
        }
    }
    std::mutex mutex_;
    std::condition_variable ready_;
    bool stop_ = false;
    std::map<std::string, std::shared_ptr<agent_lsp_code_provider>> providers_;
    std::deque<std::shared_ptr<agent_lsp_code_provider>> queue_;
    std::shared_ptr<agent_lsp_code_provider> active_;
    std::thread worker_;
};
source_providers & pool() { static source_providers providers; return providers; }
common_tool_execution_result failure(const std::exception & e) {
    return common_tool_execution_result::failure("tool.project.sources.invalid", common_tool_failure_class::validation, false, e.what());
}
}
std::string agent_project_source_index_database(const common_agent_scope & scope, const json & source,
        const json & profile, const agent_host_diagnostics_config & diagnostics) {
    return database_cache(scope, source, profile, diagnostics);
}

void agent_start_project_source_index(const common_agent_scope & scope, const json & source, const agent_host_diagnostics_config & diagnostics) {
    pool().enqueue(scope, source, diagnostics);
}
void agent_bind_project_sources(common_native_tool_bindings & bindings, agent_resource_store & store,
        const agent_host_diagnostics_config & diagnostics, const common_agent_sandbox_host_config & sandbox,
        const std::string & legacy_namespace, const std::string & legacy_project) {
    const auto scope = bindings.tool_scope;
    // Bind resource authority per caller, including receipt-only analysis when
    // no live project source remains. Legacy paths still resolve a source below.
    if (diagnostics.native_crash_backend != "none") {
        bindings.diagnostics_native_crash = [diagnostics, root = bindings.repository_root,
                resources = bindings.resource_runtime](const std::string & input) {
            return agent_execute_native_crash(input, diagnostics.native_crash_backend, diagnostics.gdb_executable,
                diagnostics.cdb_executable, root, {diagnostics.native_crash_timeout_ms, diagnostics.native_crash_max_frames,
                    diagnostics.native_crash_max_threads, diagnostics.native_crash_max_output_bytes}, &resources);
        };
    } else bindings.diagnostics_native_crash = {};
    if (scope.project_id.empty()) return;
    // Only the configured legacy scope can inherit the startup repository.
    // Empty/new projects never inherit another project's filesystem authority.
    if (!bindings.repository_root.empty() && scope.namespace_id == legacy_namespace && scope.project_id == legacy_project) {
        const auto state = agent_project_sources::instance().execute(store, scope, {{"operation", "list"}}, false);
        if (state.at("revision") == 0) {
            json profiles = json::array();
            auto database = !diagnostics.compile_commands_source.empty() ? diagnostics.compile_commands_source :
                diagnostics.compile_commands_destination.empty() ? diagnostics.compile_commands : diagnostics.compile_commands_destination;
            std::error_code ec;
            auto path = std::filesystem::u8path(database);
            if (std::filesystem::is_directory(path, ec)) path /= "compile_commands.json";
            if (std::filesystem::is_regular_file(path, ec)) profiles.push_back({{"id", "legacy"}, {"compile_commands", std::filesystem::absolute(path).string()}});
            std::vector<std::string> development;
            for (const auto & entry : sandbox.development_targets) development.push_back(entry.first);
            auto proposal = agent_project_sources::instance().execute(store, scope, {{"operation", "propose"},
                {"source", {{"name", "Legacy repository"}, {"root", bindings.repository_root},
                    {"kind", std::filesystem::exists(std::filesystem::path(bindings.repository_root) / ".git") ? "git" : "directory"},
                    {"writable", true}, {"profiles", profiles}, {"development_profiles", development}}}}, false);
            const auto approved = agent_project_sources::instance().execute(store, scope, {{"operation", "approve"},
                {"proposal_id", proposal["proposal_id"]}, {"expected_revision", proposal["revision"]}}, true);
            agent_start_project_source_index(scope, approved.at("sources").back(), diagnostics);
        }
    }
    bindings.check_project_source = [&store, scope](const common_source_reference & reference) -> json {
        try {
            const auto state = agent_project_sources::instance().execute(store, scope, {{"operation", "list"}}, false);
            for (const auto & source : state["sources"]) {
                const auto result = common_repository_source_check(source.at("root").get<std::string>(), reference);
                // A source check verifies repository identity before comparing revisions.
                if (result.value("status", std::string{}) != "unknown" || result.contains("current_revision")) return result;
            }
        } catch (const std::exception &) {}
        return {{"status", "unknown"}, {"reason", "source_not_registered_or_unavailable"}};
    };
    auto base = bindings;
    base.resolve_project_source = {};
    base.project_sources = {};
    bindings.project_sources = [&store, scope, diagnostics, sandbox](const std::string & operation, const std::string & input) {
        try {
            auto request = json::parse(input); request["operation"] = operation;
            if (operation == "propose_development") common_development_spec::resolve(request.at("spec"),sandbox.development_targets);
            if (operation == "propose") agent_validate_project_source_profiles(request.at("source"), sandbox);
            auto result = agent_project_sources::instance().execute(store, scope, request, false);
            if (operation == "list") {
                if (request.contains("expected_revision") && request["expected_revision"] != result["revision"])
                    throw std::runtime_error("Source inventory changed; restart paging from offset zero.");
                result["lifecycle_adapters"]=json::array();
                for (const auto & item : sandbox.development_targets) {
                    const auto system=common_agent_development_adapter_system(item.second);
                    if (!system.empty()) result["lifecycle_adapters"].push_back({{"id",item.first},{"system",system}});
                }
                const auto offset = request.value("offset", size_t(0));
                const auto limit = request.value("limit", size_t(8));
                const auto total = std::max(result["sources"].size(), result["proposals"].size());
                json page = {{"schema", "project-source-inventory.v1"}, {"revision", result["revision"]},
                    {"default_source", result["default_source"]}, {"lifecycle_adapters",result["lifecycle_adapters"]}, {"sources", json::array()}, {"proposals", json::array()},
                    {"source_count", result["sources"].size()}, {"proposal_count", result["proposals"].size()},
                    {"truncated", offset + limit < total}, {"next_offset", offset + limit < total ? json(offset + limit) : json(nullptr)}};
                page["coverage"]={{"sources",{{"complete",offset==0 && offset+limit>=result["sources"].size()},{"scope","authorized_project_sources"}}},
                    {"lifecycle_adapters",{{"complete",true},{"scope","compatible_configured_host_adapters_for_caller"}}},
                    {"execution_environment",{{"complete",false},{"status","not_checked"},{"reason","Listing configuration does not probe runtime readiness"}}}};
                page["limitations"]=json::array({"An empty complete adapter inventory means no compatible adapter is available to this caller; it does not prove that the machine has no build environment."});
                for (size_t i = offset; i < result["sources"].size() && i < offset + limit; ++i) {
                    const auto & source = result["sources"][i];
                    json profiles = json::array();
                    for (const auto & profile : source["profiles"]) {
                        json status;
                        try {
                            auto provider = pool().get(scope, source, profile, diagnostics);
                            const auto observed = provider ? pool().status(provider) : json{{"state", "provider_unavailable"}};
                            status = {{"state", observed.value("state", std::string("unknown"))}, {"index_coverage", "unknown"}};
                        } catch (const std::exception & e) { status = {{"state", "error"}, {"summary", e.what()}}; }
                        profiles.push_back({{"id", profile["id"]}, {"server", profile.value("server", std::string("clangd"))}, {"status", status}});
                    }
                    page["sources"].push_back({{"source_id", source["source_id"]}, {"name", source["name"]},
                        {"kind", source["kind"]}, {"writable", source["writable"]}, {"profiles", profiles}, {"development_specs",source.value("development_specs",json::array())},{"development_profiles",source.value("development_profiles",json::array())}});
                }
                for (size_t i = offset; i < result["proposals"].size() && i < offset + limit; ++i) {
                    const auto & proposal = result["proposals"][i]; const auto & source = proposal["source"];
                    page["proposals"].push_back({{"id", proposal["id"]}, {"name", source["name"]}, {"root", source["root"]},
                        {"kind", source["kind"]}, {"writable", source["writable"]}});
                }
                result = std::move(page);
            }
            return common_tool_execution_result::success(result.dump());
        } catch (const std::exception & e) { return failure(e); }
    };
    bindings.resolve_project_source = [base, &store, scope, diagnostics, sandbox](const std::string & id, const std::string & profile,
            common_native_tool_bindings & resolved, std::string & error) {
        try {
            const auto source = agent_project_sources::instance().resolve(store, scope, id, profile);
            resolved = base;
            resolved.repository_root = source.at("root").get<std::string>();
            json profile_ids = json::array();
            for (const auto & item : source["profiles"]) profile_ids.push_back(item["id"]);
            resolved.project_source = {{"source_id", source["source_id"]}, {"registry_revision", source["registry_revision"]},
                {"kind", source["kind"]}, {"writable", source["writable"]},
                {"analysis_profile", source["analysis_profile"].is_null() ? json(nullptr) : source["analysis_profile"]["id"]},
                {"available_analysis_profiles", profile_ids}};
            resolved.code_symbols = {}; resolved.code_references = {}; resolved.code_calls = {}; resolved.code_syntax = {};
            resolved.diagnostics_symbol = {}; resolved.diagnostics_references = {}; resolved.diagnostics_call_hierarchy = {};
            resolved.code_status = {}; resolved.code_refresh = {}; resolved.code_compile_commands.clear();
            std::shared_ptr<agent_lsp_code_provider> provider;
            try { provider = pool().get(scope, source, source["analysis_profile"], diagnostics); }
            catch (const std::exception & e) {
                const std::string message = e.what();
                const auto unavailable = [message](const std::string &) {
                    return common_tool_execution_result::failure("tool.code.source_profile_unavailable", common_tool_failure_class::execution, true, message);
                };
                resolved.code_symbols = unavailable; resolved.code_references = unavailable; resolved.code_calls = unavailable;
                resolved.code_status = [message, backend = source["analysis_profile"].value("server", std::string("clangd"))]() { return common_tool_execution_result::success(json{{"backend", backend}, {"state", "error"},
                    {"compile_commands_may_be_stale", true}, {"error", message}, {"index_coverage", "unknown"}}.dump()); };
            }
            if (provider) {
                if (source["analysis_profile"].value("server", std::string("clangd")) == "clangd")
                    resolved.code_compile_commands = database_cache(scope, source, source["analysis_profile"], diagnostics);
                agent_bind_code_provider(resolved, provider, resolved.code_compile_commands);
            }
            resolved.diagnostics_symbol = resolved.code_symbols;
            resolved.diagnostics_references = resolved.code_references;
            resolved.diagnostics_call_hierarchy = resolved.code_calls;
            resolved.diagnostics_native_crash = [diagnostics, root = resolved.repository_root, resources = resolved.resource_runtime](const std::string & input) {
                return agent_execute_native_crash(input, diagnostics.native_crash_backend, diagnostics.gdb_executable,
                    diagnostics.cdb_executable, root, {diagnostics.native_crash_timeout_ms, diagnostics.native_crash_max_frames,
                        diagnostics.native_crash_max_threads, diagnostics.native_crash_max_output_bytes}, &resources);
            };
            auto source_sandbox = sandbox;
            const auto resolve_path = [&](std::string & value) {
                if (value.empty()) return;
                auto path = std::filesystem::u8path(value);
                if (path.is_relative()) value = (std::filesystem::u8path(resolved.repository_root) / path).lexically_normal().string();
            };
            resolve_path(source_sandbox.workspace.workspace_root); resolve_path(source_sandbox.workspace.artifact_root);
            for (auto it = source_sandbox.development_targets.begin(); it != source_sandbox.development_targets.end();) {
                if (common_agent_development_adapter_system(it->second).empty() && std::find(source.at("development_profiles").begin(), source.at("development_profiles").end(), it->first) == source.at("development_profiles").end())
                    it = source_sandbox.development_targets.erase(it);
                else ++it;
            }
            json dynamic_metadata=json::array();
            for (const auto & spec : source.value("development_specs",json::array())) {
                const auto target=spec.at("id").get<std::string>();
                json metadata={{"target",target},{"unit",spec.at("unit")},{"configuration",spec.at("configuration")},{"filters",json::array()},{"source_paths",json::array({spec.at("unit")})}};
                try {
                    if (common_development_spec::manifest_hash(resolved.repository_root,spec.at("unit"))!=spec.at("manifest_sha256")) throw std::runtime_error("Unit manifest changed; review a new specification");
                    source_sandbox.development_targets[target]=common_development_spec::resolve(spec,sandbox.development_targets);
                    metadata["readiness"]="configured";
                } catch (const std::exception & e) { metadata["readiness"]="unavailable";metadata["reason"]=e.what(); }
                dynamic_metadata.push_back(metadata);
            }
            const auto sandbox_assembly = make_agent_host_sandbox_assembly({source_sandbox, scope, &store, source.at("source_id").get<std::string>()});
            resolved.sandbox_execute = sandbox_assembly.execute;
            resolved.debug_command = sandbox_assembly.debug_command;
            const auto execute=resolved.sandbox_execute;
            const auto specs=source.value("development_specs",json::array());
            const auto runtime=resolved.resource_runtime;
            resolved.sandbox_execute=[execute,specs,runtime](common_agent_sandbox_request request) {
                for (const auto & spec : specs) {
                    if (request.logical_target!=spec.at("id")) continue;
                    std::string text,error;
                    if (!runtime.store || request.source_snapshot_ref.empty() || !runtime.store->read_text(request.source_snapshot_ref,
                            make_agent_resource_read_authority(runtime),16*1024*1024,text,error))
                        return common_tool_execution_result::failure("development.spec.snapshot_required",common_tool_failure_class::policy,false,"Project profile requires a complete source snapshot");
                    const auto snapshot=json::parse(text,nullptr,false);
                    const bool matched=common_development_spec::snapshot_matches(snapshot,spec);
                    if (!matched) return common_tool_execution_result::failure("development.spec.stale_manifest",common_tool_failure_class::policy,false,"Execution snapshot does not match the reviewed unit manifest");
                }
                return execute(std::move(request));
            };
            resolved.development_test_metadata = json::array();
            for (const auto & id : source.at("development_profiles")) {
                const auto it = sandbox.development_targets.find(id.get<std::string>());
                if (it == sandbox.development_targets.end()) throw std::runtime_error("Approved development profile is no longer configured.");
                json filters = json::array(); for (const auto & filter : it->second.test_filters) filters.push_back(filter.first);
                resolved.development_test_metadata.push_back({{"target", id}, {"source_paths", it->second.source_paths}, {"filters", filters}});
            }
            for (const auto & adapter : sandbox.development_targets) {
                const auto system=common_agent_development_adapter_system(adapter.second);
                if (!system.empty()) resolved.development_test_metadata.push_back({{"target",adapter.first},{"build_system",system},{"kind","host_lifecycle_adapter"},{"unit_required",true},{"source_paths",json::array()},{"filters",json::array()}});
            }
            for (const auto & item : dynamic_metadata) resolved.development_test_metadata.push_back(item);
            error.clear(); return true;
        } catch (const std::exception & e) { error = e.what(); return false; }
    };
}

void agent_stop_project_source_index(const common_agent_scope & scope, const std::string & source_id) { pool().revoke(scope, source_id); }

void agent_validate_project_source_profiles(const json & source, const common_agent_sandbox_host_config & sandbox) {
    for (const auto & spec : source.value("development_specs",json::array())) common_development_spec::resolve(spec,sandbox.development_targets);
    for (const auto & id : source.value("development_profiles", std::vector<std::string>{}))
        if (!sandbox.development_targets.count(id)) throw std::runtime_error("Source references an unknown host development profile.");
}

json agent_project_source_index_status(const common_agent_scope & scope, const json & source,
        const agent_host_diagnostics_config & diagnostics) {
    json result = json::array();
    for (const auto & profile : source.at("profiles")) {
        json status;
        try {
            auto provider = pool().get(scope, source, profile, diagnostics);
            status = provider ? pool().status(provider) : json{{"state", "provider_unavailable"}};
        } catch (const std::exception & e) { status = {{"state", "error"}, {"summary", e.what()}}; }
        result.push_back({{"profile", profile.at("id")}, {"status", status}});
    }
    return result;
}

agent_project_source_index_lifetime::~agent_project_source_index_lifetime() {
    pool().shutdown();
}
