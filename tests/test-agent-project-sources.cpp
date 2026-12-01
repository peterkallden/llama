#include "tools/agent/host/agent-project-source-bindings.h"
#include "tools/agent/host/agent-project-sources.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "agent/tooling/adapters/tool-adapters.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>

namespace {
using json = nlohmann::ordered_json;
void require(bool condition, const char * message) { if (!condition) throw std::runtime_error(message); }
template<class F> void denied(F action) { bool failed = false; try { action(); } catch (const std::exception &) { failed = true; } require(failed, "expected rejection"); }
}
int main() {
    agent_project_source_index_lifetime source_index_lifetime;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("llama-project-sources-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "a"); fs::create_directories(root / "b");
    { std::ofstream(root / "a/file.txt") << "repository A\n"; std::ofstream(root / "b/file.txt") << "repository B\n"; }
    agent_resource_store_config config;
    config.blob_backend = "in-memory"; config.metadata_backend = "in-memory";
    std::string error;
    auto store = make_agent_resource_store(config, error); require(bool(store), "resource store");
    common_agent_scope scope; scope.namespace_id = "source-tests"; scope.project_id = "one";
    auto other = scope; other.project_id = "two";
    auto & service = agent_project_sources::instance();
    const auto propose = [&](const char * directory, bool writable) {
        return service.execute(*store, scope, {{"operation", "propose"}, {"source", {{"name", directory},
            {"kind", "directory"}, {"root", (root / directory).string()}, {"writable", writable}}}}, false);
    };
    auto a = propose("a", false);
    denied([&] { service.resolve(*store, scope, "", ""); });
    denied([&] { service.execute(*store, scope, {{"operation", "approve"}, {"proposal_id", a["proposal_id"]}, {"expected_revision", a["revision"]}}, false); });
    auto state = service.execute(*store, scope, {{"operation", "approve"}, {"proposal_id", a["proposal_id"]}, {"expected_revision", a["revision"]}}, true);
    const auto id_a = state["sources"][0]["source_id"].get<std::string>();
    auto b = propose("b", true);
    denied([&] { service.execute(*store, scope, {{"operation", "approve"}, {"proposal_id", b["proposal_id"]}, {"expected_revision", 0}}, true); });
    state = service.execute(*store, scope, {{"operation", "approve"}, {"proposal_id", b["proposal_id"]}, {"expected_revision", b["revision"]}}, true);
    const auto id_b = state["sources"][1]["source_id"].get<std::string>();
    require(service.resolve(*store, scope, "", "")["source_id"] == id_a, "default source");
    require(service.resolve(*store, scope, id_b, "")["root"] == fs::canonical(root / "b").string(), "explicit source");
    denied([&] { service.resolve(*store, other, id_a, ""); });
    denied([&] { service.resolve(*store, scope, id_a, "missing-profile"); });
    denied([&] { service.execute(*store, other, {{"operation", "approve"}, {"proposal_id", a["proposal_id"]}, {"expected_revision", 0}}, true); });
    require(service.execute(*store, other, {{"operation", "list"}}, false)["sources"].empty(), "project isolation");

    common_native_tool_bindings bindings;
    bindings.tool_scope = scope;
    bindings.resource_runtime.store = store.get();
    bindings.resolve_project_source = [bindings, &service, &store, scope](const std::string & id, const std::string & profile,
            common_native_tool_bindings & selected, std::string & failure) {
        try { const auto source = service.resolve(*store, scope, id, profile); selected = bindings;
            selected.repository_root = source["root"].get<std::string>(); selected.project_source = source; return true;
        } catch (const std::exception & e) { failure = e.what(); return false; }
    };
    common_tool_catalog catalog; common_tool_bootstrap_result boot;
    require(catalog.bootstrap("developer-read", boot, error), "catalog bootstrap");
    common_tool_profile profile = *catalog.find_profile("developer-read");
    profile.id = "source-tests";
    profile.members.push_back({"workspace.patch"});
    profile.members.push_back({"context.resolve"});
    profile.members.push_back({"development.test"});
    require(catalog.bootstrap("source-tests", boot, error, {}, {{"source-tests", profile}}), "write profile");
    common_tool_registry tools; common_tool_adapter_result registered;
    require(common_register_native_tool_adapters(catalog, "source-tests", bindings, tools, registered, error), "source-aware adapters");
    auto read_a = tools.execute({"repository.read", json{{"path", "file.txt"}, {"source_id", id_a}}.dump()});
    auto read_b = tools.execute({"repository.read", json{{"path", "file.txt"}, {"source_id", id_b}}.dump()});
    require(read_a.ok && read_a.output.find("repository A") != std::string::npos, "source A read");
    require(read_b.ok && read_b.output.find("repository B") != std::string::npos, "source B read");
    require(json::parse(read_b.output)["project_source"]["source_id"] == id_b, "result identity");
    require(!tools.execute({"repository.read", json{{"path", "../a/file.txt"}, {"source_id", id_b}}.dump()}).ok, "path escape");
    require(!tools.execute({"repository.read", json{{"path", "file.txt"}, {"source_id", "unknown"}}.dump()}).ok, "no unknown-source fallback");
    const auto patch_arguments = json{{"path", "file.txt"}, {"source_id", id_a},
        {"expected_hash", json::parse(read_a.output)["sha256"]}, {"operations", json::array({
            {{"type", "replace_range"}, {"start_line", 1}, {"end_line", 1}, {"content", "changed"}}})}};
    auto readonly_patch = tools.execute({"workspace.patch", patch_arguments.dump()});
    require(!readonly_patch.ok && readonly_patch.failure_code == "tool.project.source_read_only", "read-only source patch");
    agent_resource_put_request manifest;
    manifest.name = "source-a-manifest.json"; manifest.namespace_id = scope.namespace_id;
    manifest.project_id = scope.project_id; manifest.scope = common_runtime_resource_scope::project;
    manifest.text = json{{"schema", "code-source-snapshot.v1"}, {"complete", true}, {"files", json::array()},
        {"project_source", {{"source_id", id_a}}}}.dump();
    agent_resource_descriptor descriptor;
    require(store->put_text(manifest, descriptor, error), "snapshot fixture");
    auto wrong_snapshot = patch_arguments; wrong_snapshot["source_id"] = id_b;
    wrong_snapshot["source_snapshot_ref"] = descriptor.uri;
    auto crossed = tools.execute({"workspace.patch", wrong_snapshot.dump()});
    require(!crossed.ok && crossed.failure_code == "tool.project.snapshot_source_mismatch", "cross-source snapshot patch");
    auto mixed = tools.execute({"context.resolve", json{{"query", "Compare source files"}, {"sources", json::array({
        {{"tool", "repository.read"}, {"arguments", {{"path", "file.txt"}, {"source_id", id_a}}}},
        {{"tool", "repository.read"}, {"arguments", {{"path", "file.txt"}, {"source_id", id_b}}}}})}}.dump()});
    require(!mixed.ok && mixed.failure_code == "tool.project.composite_source_mismatch", "mixed-source composite");
    auto build = tools.execute({"development.test", json{{"target", "unapproved"}, {"source_id", id_b}}.dump()});
    require(!build.ok && build.failure_code == "tool.project.development_profile_denied", "development target approval");
    agent_resource_read_authority ordinary;
    ordinary.namespace_id = scope.namespace_id; ordinary.project_id = scope.project_id;
    std::vector<agent_resource_descriptor> visible;
    require(store->list(ordinary, visible, error), "ordinary resource listing");
    for (const auto & resource : visible) require(resource.name.rfind("project-sources-r", 0) != 0, "host registry leaked to model resource inventory");
    auto tenant = scope; tenant.namespace_id = "another-tenant";
    denied([&] { service.resolve(*store, tenant, id_a, ""); });
    state = service.execute(*store, scope, {{"operation", "remove"}, {"source_id", id_a}, {"expected_revision", state["revision"]}}, true);
    require(!tools.execute({"repository.read", json{{"path", "file.txt"}, {"source_id", id_a}}.dump()}).ok, "stale view revocation");
    require(service.resolve(*store, scope, "", "")["source_id"] == id_b, "sole remaining source");
    state = service.execute(*store, scope, {{"operation", "remove"}, {"source_id", id_b}, {"expected_revision", state["revision"]}}, true);
    denied([&] { service.resolve(*store, scope, "", ""); });
    common_native_tool_bindings legacy;
    legacy.tool_scope.namespace_id = "legacy-namespace"; legacy.tool_scope.project_id = "legacy-project";
    legacy.repository_root = (root / "a").string(); legacy.resource_runtime.store = store.get();
    agent_host_diagnostics_config diagnostics; diagnostics.semantic_backend = "text";
    common_agent_sandbox_host_config sandbox;
    agent_bind_project_sources(legacy, *store, diagnostics, sandbox, "legacy-namespace", "legacy-project");
    common_native_tool_bindings selected;
    require(legacy.resolve_project_source("", "", selected, error) && selected.repository_root == fs::canonical(root / "a").string(), "legacy scope migration");
    auto unrelated = legacy;
    unrelated.tool_scope.project_id = "new-project"; unrelated.resolve_project_source = {}; unrelated.project_sources = {};
    agent_bind_project_sources(unrelated, *store, diagnostics, sandbox, "legacy-namespace", "legacy-project");
    require(!unrelated.resolve_project_source("", "", selected, error), "new project inherited legacy authority");
    fs::remove_all(root);
}
