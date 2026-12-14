#include "tools/agent/host/agent-project-source-bindings.h"
#include "tools/agent/host/agent-project-sources.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "agent/tooling/adapters/tool-adapters.h"
#include "agent/interaction.h"
#include "agent/sandbox/development-spec.h"
#include "agent/tooling/contracts/schema-contract.h"
#include "plan/plan-bindings.h"
#include "agent/tooling/schema/tool-schema-compact.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <cstdlib>
#include <sheredom/subprocess.h>

namespace {
using json = nlohmann::ordered_json;
void require(bool condition, const char * message) { if (!condition) throw std::runtime_error(message); }
template<class F> void denied(F action) { bool failed = false; try { action(); } catch (const std::exception &) { failed = true; } require(failed, "expected rejection"); }
}
static std::string cache_fixture(const std::filesystem::path & root) {
    common_agent_scope scope; scope.namespace_id = "cache-tests"; scope.project_id = "one";
    return agent_project_source_index_database(scope, {{"source_id", "source-one"}, {"root", root.string()}},
        {{"id", "cpu"}, {"compile_commands", (root / "database.json").string()}}, {});
}
int main(int argc, char ** argv) {
    if (argc == 4 && std::string(argv[1]) == "--cache-check") return cache_fixture(argv[2]) == argv[3] ? 0 : 1;
    {
        std::string error;
        const auto contract = common_project_model_tool_contract(
            "fixture.sources", "Source inventory", R"({"type":"object"})",
            R"({"type":"object","properties":{"next_offset":{"type":["integer","null"],"x-agent-role":"evidence"}}})", error);
        require(error.empty() && contract.outputs.size() == 1 &&
            contract.outputs[0].display_type == "integer|null",
            "nullable inventory output cannot be rendered for the model");
    }
    agent_project_source_index_lifetime source_index_lifetime;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("llama-project-sources-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "a"); fs::create_directories(root / "b");
    { std::ofstream(root / "a/file.txt") << "repository A\n"; std::ofstream(root / "b/file.txt") << "repository B\n"; }
    {
        const char * original = std::getenv("LLAMA_CACHE");
        const bool had_original = original != nullptr;
        const std::string saved = original ? original : "";
        const auto base = (root / "persistent-cache").string();
#ifdef _WIN32
        _putenv_s("LLAMA_CACHE", base.c_str());
#else
        setenv("LLAMA_CACHE", base.c_str(), 1);
#endif
        const auto cache = cache_fixture(root);
        require(cache == cache_fixture(root), "cache is not stable");
        const auto directory = fs::path(cache).parent_path();
        require(fs::is_directory(directory), "cache directory missing");
        { std::ofstream(directory / "restart-marker") << "retained"; }
        const auto executable = fs::absolute(argv[0]).string();
        const auto fixture_root = root.string();
        const char * command[] = {executable.c_str(), "--cache-check", fixture_root.c_str(), cache.c_str(), nullptr};
        subprocess_s child{};
        require(subprocess_create(command, subprocess_option_inherit_environment, &child) == 0, "cache restart process");
        int exit_code = -1;
        subprocess_join(&child, &exit_code); subprocess_destroy(&child);
        require(exit_code == 0 && fs::exists(directory / "restart-marker"), "cache not reused across processes");
        common_agent_scope key_scope; key_scope.namespace_id = "cache-tests"; key_scope.project_id = "one";
        const json source = {{"source_id", "source-one"}, {"root", root.string()}};
        const json profile = {{"id", "cpu"}, {"compile_commands", (root / "database.json").string()}};
        const auto path_for = [&](const auto & scope, const auto & src, const auto & prof) {
            return agent_project_source_index_database(scope, src, prof, {});
        };
        auto different_scope = key_scope; different_scope.project_id = "two";
        require(path_for(different_scope, source, profile) != cache, "project cache collision");
        different_scope = key_scope; different_scope.namespace_id = "other";
        require(path_for(different_scope, source, profile) != cache, "namespace cache collision");
        auto different_source = source; different_source["source_id"] = "source-two";
        require(path_for(key_scope, different_source, profile) != cache, "source cache collision");
        auto different_profile = profile; different_profile["id"] = "gpu";
        require(path_for(key_scope, source, different_profile) != cache, "profile cache collision");
        different_profile = profile; different_profile["compile_commands"] = (root / "other.json").string();
        require(path_for(key_scope, source, different_profile) != cache, "database cache collision");
#ifndef _WIN32
        const auto forbidden = fs::perms::group_all | fs::perms::others_all;
        require((fs::status(directory).permissions() & forbidden) == fs::perms::none, "cache directory is not private");
        { std::ofstream(root / "target.json") << "[]"; }
        fs::create_symlink(root / "target.json", cache);
        denied([&] { cache_fixture(root); });
        fs::remove(cache);
        const auto cache_root = directory.parent_path();
        fs::rename(cache_root, root / "saved-cache");
        fs::create_directory_symlink(root / "saved-cache", cache_root);
        denied([&] { cache_fixture(root); });
        fs::remove(cache_root); fs::rename(root / "saved-cache", cache_root);
#endif
#ifdef _WIN32
        _putenv_s("LLAMA_CACHE", had_original ? saved.c_str() : "");
#else
        if (had_original) setenv("LLAMA_CACHE", saved.c_str(), 1); else unsetenv("LLAMA_CACHE");
#endif
    }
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
    {
        common_native_tool_bindings inventory;
        inventory.tool_scope = scope;
        agent_bind_project_sources(inventory, *store, {}, {}, "legacy", "legacy");
        const auto page = inventory.project_sources("list", "{}");
        require(page.ok, "source inventory fixture failed");
        const auto evidence=json::parse(page.output);
        require(evidence["coverage"]["lifecycle_adapters"]["complete"]==true && evidence["lifecycle_adapters"].empty(),"empty adapter coverage missing");
        require(evidence["coverage"]["execution_environment"]["status"]=="not_checked","inventory incorrectly probed runtime");
        const auto * producer = catalog.find_definition("project.sources.list");
        const auto * consumer = catalog.find_definition("repository.read");
        require(producer && consumer, "source contracts are missing");
        const auto model_result = json::parse(common_tool_model_result_schema(*producer));
        for (const auto * field : {"default_source", "sources", "revision", "truncated", "next_offset", "lifecycle_adapters", "coverage", "limitations"})
            require(model_result["properties"].contains(field), "model projection dropped inventory or paging evidence");
        std::string normalized;
        require(producer && consumer && common_schema_normalize_and_validate_object(page.output,
            producer->result_schema_json, normalized, error), "inventory output disagrees with its published schema");
        common_plan_state plan;
        common_plan_step source{"inventory", "Sources", "List sources"};
        source.status = common_plan_step_status::completed;
        source.tool_call = common_plan_tool_call{"project.sources.list", "{}"};
        plan.steps.push_back(source);
        plan.observations.push_back({"tool:inventory:1", "project.sources.list", page.output, 1.0f, {}, {}, 0});
        common_plan_step read{"read", "Read", "Read a source file"};
        read.tool_call = common_plan_tool_call{"repository.read", R"({"path":"file.txt","source_id":{"$from_step":"inventory","$json_pointer":"/default_source"}})"};
        const auto resolver = [&](const std::string & name, auto & contract, std::string & e) {
            const auto * definition = catalog.find_definition(name);
            return definition && common_plan_dataflow_contract_from_schemas(name, definition->input_schema_json,
                definition->result_schema_json, contract, e);
        };
        require(common_plan_materialize_tool_arguments(plan, read, read.tool_call->arguments_json,
            normalized, error, resolver), "typed inventory default-source binding failed");
        require(json::parse(normalized)["source_id"] == json::parse(page.output)["default_source"], "source identity changed in binding");
        read.tool_call->arguments_json = R"({"source_id":{"$from_step":"inventory","$json_pointer":"/result"}})";
        require(!common_plan_materialize_tool_arguments(plan, read, read.tool_call->arguments_json, normalized, error, resolver),
            "nonexistent inventory field was guessed or accepted");
    }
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
    require(!build.ok && build.failure_code == "tool.development.unknown_target" && build.retryable, "unknown target must request discovery");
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
    legacy.operation_reviews = {{"workspace.patch", "ask"}, {"development.build", "ask"}};
    legacy.operation_review_policy_id = "review-profile";
    legacy.operation_dispatch_allowed = [] { return false; };
    legacy.operation_review_state = std::make_shared<common_agent_interaction_state>(common_agent_interaction_host_surface::trusted_review);
    agent_bind_project_sources(legacy, *store, diagnostics, sandbox, "legacy-namespace", "legacy-project");
    common_native_tool_bindings selected;
    require(legacy.resolve_project_source("", "", selected, error) && selected.repository_root == fs::canonical(root / "a").string(), "legacy scope migration");
    require(selected.operation_reviews == legacy.operation_reviews && selected.operation_review_state == legacy.operation_review_state &&
        selected.operation_review_policy_id == legacy.operation_review_policy_id && selected.operation_dispatch_allowed &&
        !selected.operation_dispatch_allowed(), "source rebinding lost operation review");
    auto unrelated = legacy;
    unrelated.tool_scope.project_id = "new-project"; unrelated.resolve_project_source = {}; unrelated.project_sources = {};
    agent_bind_project_sources(unrelated, *store, diagnostics, sandbox, "legacy-namespace", "legacy-project");
    require(!unrelated.resolve_project_source("", "", selected, error), "new project inherited legacy authority");
    {
        common_agent_scope languages = scope; languages.project_id = "language-profiles";
        std::ofstream(root / "a/Cargo.toml") << "[package]\nname=\"fixture\"\nversion=\"0.1.0\"\n";
        std::ofstream(root / "a/Fixture.csproj") << "<Project />";
        const json profiles = json::array({{{"id", "rust"}, {"server", "rust-analyzer"}, {"project_file", "Cargo.toml"}},
            {{"id", "dotnet"}, {"server", "csharp-ls"}, {"project_file", "Fixture.csproj"}}});
        auto proposed = service.execute(*store, languages, {{"operation", "propose"}, {"source", {{"name", "mixed"}, {"kind", "directory"}, {"root", (root / "a").string()}, {"profiles", profiles}}}}, false);
        const auto approved = service.execute(*store, languages, {{"operation", "approve"}, {"proposal_id", proposed["proposal_id"]}, {"expected_revision", proposed["revision"]}}, true);
        const auto id = approved["sources"][0]["source_id"].get<std::string>();
        require(service.resolve(*store, languages, id, "rust")["analysis_profile"]["server"] == "rust-analyzer", "Rust profile lost");
        require(service.resolve(*store, languages, id, "dotnet")["analysis_profile"]["server"] == "csharp-ls", "C# profile lost");
        denied([&] { service.resolve(*store, languages, id, "missing"); });
        denied([&] { service.resolve(*store, other, id, "rust"); });
        auto invalid = profiles; invalid[0]["server"] = "arbitrary-executable";
        denied([&] { service.execute(*store, languages, {{"operation", "propose"}, {"source", {{"name", "invalid"}, {"root", (root / "a").string()}, {"profiles", invalid}}}}, false); });
    }
    {
        common_agent_scope profile_scope=scope;profile_scope.project_id="development-specs";
        fs::create_directories(root/"a/nested");
        std::ofstream(root/"a/nested/Cargo.toml") << "[workspace]\n";
        auto proposed=service.execute(*store,profile_scope,{{"operation","propose"},{"source",{{"name","builds"},{"root",(root/"a").string()},{"kind","directory"}}}},false);
        auto approved=service.execute(*store,profile_scope,{{"operation","approve"},{"proposal_id",proposed["proposal_id"]},{"expected_revision",proposed["revision"]}},true);
        const auto id=approved["sources"][0]["source_id"];
        json spec={{"id","nested-release"},{"adapter_profile","cargo-adapter"},{"system","cargo"},{"unit","nested/Cargo.toml"},{"configuration","Release"}};
        common_agent_development_target_profile adapter;
        adapter.build_program="python3";adapter.build_arguments={"/opt/agent-development-lifecycle.py","--system","cargo","--source","/workspace/source","--work","/workspace/writable/lifecycle"};
        common_agent_sandbox_host_config host;host.development_targets["cargo-adapter"]=adapter;
        auto explicit_adapter=adapter;
        explicit_adapter.lifecycle_system="cargo";
        {
            common_agent_sandbox_request run;
            run.command.program="agent.development.build";
            run.command.arguments={"host-cargo","--unit=nested/Cargo.toml","--configuration=bench"};
            std::string error;
            require(common_agent_sandbox_resolve_development_target(run,{{"host-cargo",explicit_adapter}},error),"per-run lifecycle choice rejected");
            require(std::find(run.command.arguments.begin(),run.command.arguments.end(),"nested/Cargo.toml")!=run.command.arguments.end(),"unit lost");
            run.command.program="agent.development.build";run.command.arguments={"host-cargo","--unit=../Cargo.toml"};
            require(!common_agent_sandbox_resolve_development_target(run,{{"host-cargo",explicit_adapter}},error),"unit escaped source");
        }

        explicit_adapter.build_arguments={"/opt/custom-driver.py"};
        const auto explicit_profile=common_development_spec::resolve(spec,{{"cargo-adapter",explicit_adapter}});
        require(explicit_profile.build_arguments[1]=="--unit" && explicit_profile.build_arguments.back()=="Release","explicit adapter resolution failed");
        common_agent_sandbox_request typed_request;
        typed_request.command.program="agent.development.build";
        typed_request.command.arguments={"nested-release"};
        std::string typed_error;
        require(common_agent_sandbox_resolve_development_target(typed_request,{{"nested-release",explicit_profile}},typed_error),"typed execution resolution failed");
        require(typed_request.result_schema=="development-lifecycle.v1" && typed_request.command.arguments.back()=="/workspace/writable/lifecycle","typed driver arguments or report contract missing");
        const auto resolved=common_development_spec::resolve(spec,host.development_targets);
        require(resolved.build_arguments.back()=="Release","spec not resolved");
        auto bad=spec;bad["unit"]="../Cargo.toml";denied([&]{common_development_spec::validate(bad);});
        bad=spec;bad["command"]="sh";denied([&]{common_development_spec::validate(bad);});
        proposed=service.execute(*store,profile_scope,{{"operation","propose_development"},{"source_id",id},{"spec",spec}},false);
        require(service.resolve(*store,profile_scope,id,"")["development_specs"].empty(),"proposal granted access");
        denied([&]{service.execute(*store,profile_scope,{{"operation","approve"},{"proposal_id",proposed["proposal_id"]},{"expected_revision",proposed["revision"]}},false);});
        approved=service.execute(*store,profile_scope,{{"operation","approve"},{"proposal_id",proposed["proposal_id"]},{"expected_revision",proposed["revision"]}},true);
        const auto record=service.resolve(*store,profile_scope,id,"");
        require(approved["sources"].size()==1 && record["development_specs"].size()==1,"profile update replaced source identity");
        require(record["development_specs"][0].contains("manifest_sha256"),"manifest guard missing");
        common_native_tool_bindings project_bindings;
        project_bindings.tool_scope.namespace_id=profile_scope.namespace_id;
        project_bindings.tool_scope.project_id=profile_scope.project_id;
        project_bindings.resource_runtime.store=store.get();
        agent_host_diagnostics_config config;config.semantic_backend="text";
        agent_bind_project_sources(project_bindings,*store,config,host,"","");
        {
            auto generic=project_bindings;
            auto generic_scope=profile_scope;generic_scope.project_id="generic-lifecycle";
            const auto proposal=service.execute(*store,generic_scope,{{"operation","propose"},{"source",{{"name","generic"},{"root",(root/"a").string()},{"kind","directory"}}}},false);
            service.execute(*store,generic_scope,{{"operation","approve"},{"proposal_id",proposal["proposal_id"]},{"expected_revision",proposal["revision"]}},true);
            generic.tool_scope.project_id=generic_scope.project_id;
            agent_bind_project_sources(generic,*store,config,host,"","");
            common_native_tool_bindings bound;std::string error;
            require(generic.resolve_project_source("","",bound,error),"generic lifecycle source binding failed");
            require(std::any_of(bound.development_test_metadata.begin(),bound.development_test_metadata.end(),[](const auto & item){return item.value("kind",std::string{})=="host_lifecycle_adapter";}),"host capability hidden without project profile");
        }

        common_native_tool_bindings selected_profile;std::string profile_error;
        require(project_bindings.resolve_project_source(id.get<std::string>(),"",selected_profile,profile_error),"approved profile cannot be rebound");
        common_agent_sandbox_request execution;execution.logical_target="nested-release";
        require(selected_profile.sandbox_execute(execution).failure_code=="development.spec.snapshot_required","profile accepted execution without snapshot");

        auto request=spec;request["id"]="next";
        proposed=service.execute(*store,profile_scope,{{"operation","propose_development"},{"source_id",id},{"spec",request}},false);
        std::ofstream(root/"a/nested/Cargo.toml") << "changed\n";
        denied([&]{service.execute(*store,profile_scope,{{"operation","approve"},{"proposal_id",proposed["proposal_id"]},{"expected_revision",proposed["revision"]}},true);});
        require(common_development_spec::manifest_hash((root/"a").string(),"nested/Cargo.toml")!=record["development_specs"][0]["manifest_sha256"],"stale guard unchanged");
        denied([&]{common_development_spec::resolve(spec,{});});
        denied([&]{service.resolve(*store,other,id,"");});
    }
    fs::remove_all(root);
}
