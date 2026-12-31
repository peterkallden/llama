#include "tools/agent/mcp/agent-mcp-library-skills.h"
#include "tools/agent/daemon/agent-template-library.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "agent/agent-package-json.h"
#include "memory/memory-in-memory.h"
#include "plan/plan-in-memory.h"
#ifdef LLAMA_MEMORY_USE_COZO
#include "memory/cozo/memory-cozo.h"
#include "plan/cozo/plan-cozo.h"
#endif
#include "hash/hash.h"
#include "base64.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdlib>

namespace fs = std::filesystem;
static void check(bool valid, const std::string & why) {
    if (!valid) { std::cerr << why << '\n'; std::exit(1); }
}
static common_agent_bootstrap_package package_fixture(size_t count = 1) {
    common_agent_bootstrap_package package;
    package.name = "skill-fixture"; package.version = "v1";
    common_agent_bootstrap_procedure procedure;
    procedure.id = "inspect"; procedure.summary = "Inspect evidence"; procedure.content = "Read the authorized evidence.\n";
    package.procedures.push_back(procedure);
    common_agent_bootstrap_workflow workflow;
    workflow.id = "inspect-flow"; workflow.definition.workflow_ref = "workflow://fixture/inspect";
    workflow.definition.workflow_revision = "v1"; workflow.definition.family = "fixture";
    workflow.definition.graph_revision = "g1"; workflow.definition.required_capabilities = {"not-available-at-read-time"};
    package.workflows.push_back(workflow);
    for (size_t i = 0; i < count; ++i) {
        common_agent_bootstrap_blueprint blueprint;
        blueprint.id = "inspect-" + std::to_string(i);
        blueprint.selection_description = "Inspect evidence for a development task.";
        blueprint.purpose = "Use existing evidence."; blueprint.goal = "Inspect evidence";
        blueprint.success_criteria = "Sources checked"; blueprint.procedure_refs = {"inspect"};
        blueprint.workflow_bindings = {{"workflow://fixture/inspect", "v1"}};
        blueprint.required_capabilities = {"not-available-at-read-time"};
        common_plan_step step; step.id = "read"; step.title = "Read evidence"; step.objective = "Read authorized sources";
        blueprint.steps.push_back(step);
        package.blueprints.push_back(blueprint);
    }
    return package;
}
static void write_package(const fs::path & path, const common_agent_bootstrap_package & package) {
    std::string text, error;
    check(common_agent_package_to_json(package, text, error, false), error);
    std::ofstream(path) << text;
}
static agent_mcp_caller_policy caller(const std::string & project) {
    agent_mcp_caller_policy policy; policy.caller_id = "fixture"; policy.namespace_id = "test"; policy.project_id = project;
    return policy;
}
static void seed(const fs::path & root, common_memory_store & memories, common_plan_store & plans,
        agent_resource_store & resources, size_t count = 1) {
    auto package = package_fixture(count);
    write_package(root / "package.json", package);
    std::vector<common_agent_template_library_config> configs = {{"fixture", (root / "package.json").string(), "project", "test", "allowed"}};
    std::string error; size_t embeddings = 0;
    common_agent_template_library_snapshot snapshot; std::vector<common_blueprint_candidate> candidates;
    check(load_agent_template_libraries(configs, memories, plans, resources,
        [&](const std::string &, std::vector<float> & vector, std::string &) { ++embeddings; vector = {1}; return true; },
        snapshot, candidates, error), error);
    check(embeddings == 1, "fixture did not install exactly one procedure");
    agent_mcp_skill_catalog catalog, repeated;
    check(agent_mcp_load_library_skills(configs, memories, plans, resources, caller("allowed"), nullptr, catalog, error), error);
    check(catalog.skills.size() == count && embeddings == 1, "read changed stores or omitted readable capability-limited methods");
    check(agent_mcp_load_library_skills(configs, memories, plans, resources, caller("allowed"), &snapshot, repeated, error), error);
    check(catalog.revision == repeated.revision, "daemon and read-only views differ");
    common_memory_in_memory_store unopened_memories;
    common_plan_in_memory_store unopened_plans;
    check(agent_mcp_load_library_skills(configs, unopened_memories, unopened_plans, resources,
        caller("allowed"), &snapshot, repeated, error) && repeated.revision == catalog.revision,
        "snapshot-backed reads accessed live definition stores");
    const std::string uri = catalog.skills[0].manifest["uri"];
    agent_mcp_json read, get, listing;
    check(catalog.get(uri, get, error) && get["skill"] == catalog.skills[0].manifest, "get differs from manifest");
    for (const auto & file : get["skill"]["resources"]) {
        check(catalog.read(file["uri"], read, error), error);
        const auto text = read["contents"][0]["text"].get<std::string>();
        check(file["size"] == text.size() && file["digest"] == "sha256:" + hash_sha256_hex(text.data(), text.size()), "manifest bytes differ");
    }
    check(!catalog.read(uri + "/../package.json", read, error), "path traversal read succeeded");
    check(!catalog.read("file:///etc/passwd", read, error), "filesystem read succeeded");
    check(catalog.list(agent_mcp_json::object(), listing, error), error);
    const auto cursor = listing.value("nextCursor", std::string());
    if (count > 32) {
        check(listing["skills"].size() == 32 && !cursor.empty(), "pagination missing");
        check(catalog.list({{"cursor", cursor}}, listing, error) && listing["skills"].size() == count - 32, error);
    }
    agent_mcp_skill_catalog denied;
    check(agent_mcp_load_library_skills(configs, memories, plans, resources, caller("other"), nullptr, denied, error) && denied.skills.empty(), "project scope leaked");
    if (!cursor.empty()) check(!denied.list({{"cursor", cursor}}, listing, error), "scope cursor reused");
    check(agent_mcp_load_library_skills({}, memories, plans, resources, caller("allowed"), nullptr, denied, error) && denied.skills.empty(), "disabled library readable");
    check(!denied.read(uri, read, error), "disabled URI readable");
    // Rendering changes must invalidate both the immutable URI and outstanding cursors.
    std::map<std::string, common_agent_bootstrap_package> packages = {{"fixture", package}};
    std::vector<std::string> diagnostics;
    package.procedures[0].content += "Compare the observations.\n";
    packages["fixture"] = package;
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.revision != catalog.revision && !repeated.read(uri, read, error), "changed dependency reused old bytes");
    if (!cursor.empty()) check(!repeated.list({{"cursor", cursor}}, listing, error), "revision cursor reused");
    const auto procedure_revision = repeated.revision;
    packages["fixture"] = package;
    packages["fixture"].workflows[0].definition.graph_revision = "g2";
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.revision != procedure_revision, "changed workflow did not change export");
    packages["fixture"].workflows.clear();
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.skills.empty(), "missing workflow dependency exported");
    packages["fixture"] = package;
    packages["fixture"].procedures.clear();
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.skills.empty() && !diagnostics.empty(), "missing dependency exported");
    packages["fixture"] = package;
    packages["fixture"].blueprints.resize(1);
    packages["fixture"].blueprints[0].steps[0].objective.assign(9 * 1024 * 1024, 'x');
    diagnostics.clear();
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.skills.empty() && diagnostics.back().find("16 MiB") != std::string::npos, "oversized export silently truncated");
    packages["fixture"] = package;
    packages["fixture"].blueprints.resize(1);
    for (size_t i = 0; i < 510; ++i) {
        auto procedure = package.procedures[0]; procedure.id = "extra-" + std::to_string(i);
        packages["fixture"].procedures.push_back(procedure);
        packages["fixture"].blueprints[0].procedure_refs.push_back(procedure.id);
    }
    diagnostics.clear();
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.skills.empty() && diagnostics.back().find("512 files") != std::string::npos, "file budget not enforced");
    auto inactive = snapshot;
    for (auto & revision : inactive.revisions) revision.current = false;
    packages["fixture"] = package;
    agent_mcp_project_skills(inactive, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.skills.empty(), "inactive revision exported");
    agent_mcp_project_skills(snapshot, packages, caller("allowed"), repeated, diagnostics);
    check(repeated.skills.size() == count, "valid library was lost after failed renders");
    auto mixed = configs;
    mixed.push_back({"uninstalled", (root / "package.json").string(), "host", {}, {}});
    check(agent_mcp_load_library_skills(mixed, memories, plans, resources, caller("allowed"), nullptr, repeated, error) &&
        repeated.skills.size() == count, "unverified library blocked an independent verified library");
    const auto definition_id = snapshot.revisions[0].blueprints.begin()->second;
    const auto saved = plans.get(definition_id, error); check(bool(saved), error);
    check(plans.erase(definition_id, error), error);
    check(agent_mcp_load_library_skills(configs, memories, plans, resources, caller("allowed"), nullptr, repeated, error) &&
        repeated.skills.empty(), "missing installed definition was exported");
    check(!plans.get(definition_id, error), "read silently repaired a missing definition");
    check(plans.create(*saved, error), error);
    packages["fixture"] = package;
    auto & imported = packages["fixture"];
    imported.blueprints.resize(1);imported.blueprints[0].workflow_bindings.clear();
    const std::string binary("\0\xff\x01",3);
    const std::string instructions="Read [reference](references/notes.md).\n";
    imported.skill_bundles=nlohmann::ordered_json::array({{{"id",imported.blueprints[0].id},
        {"metadata",{{"name",imported.blueprints[0].id}}},{"files",nlohmann::ordered_json::array()}}}).get<std::vector<common_agent_skill_bundle>>();
    for(const auto & file:std::map<std::string,std::string>{{"SKILL.md",instructions},{"references/notes.md","Reference bytes"},{"assets/binary.dat",binary}})
        imported.skill_bundles[0].files.push_back(nlohmann::ordered_json{{"path",file.first},{"sha256",hash_sha256_hex(file.second.data(),file.second.size())},
            {"content_base64",base64::encode(file.second)}}.get<common_agent_skill_file>());
    diagnostics.clear();agent_mcp_project_skills(snapshot,packages,caller("allowed"),repeated,diagnostics);
    check(repeated.skills.size()==1,"imported file bundle not exported");
    bool source=false,blob=false,pinned=false;
    for(const auto & file:repeated.skills[0].manifest["resources"]) {
        const auto uri=file["uri"].get<std::string>();check(repeated.read(uri,read,error),error);
        const auto & content=read["contents"][0];
        if(uri.find("/source/SKILL.md")!=std::string::npos)source=content["text"]==instructions;
        else if(uri.find("/source/assets/binary.dat")!=std::string::npos)blob=content.value("blob",std::string{})==base64::encode(binary);
        else if(uri==repeated.skills[0].manifest["uri"])pinned=content["text"].get<std::string>().find(definition_id)!=std::string::npos;
    }
    check(source && blob && pinned,"imported relative files, binary bytes or pinned revision lost");
    check(embeddings == 1, "read performed embedding");
}
int main(int argc, char ** argv) {
    const bool persist = argc == 3 && std::string(argv[1]) == "--seed";
    const auto root = persist ? fs::path(argv[2]) : fs::temp_directory_path() /
        ("mcp-skills-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    std::string error;
    if (!persist) {
        common_memory_in_memory_store memories; common_plan_in_memory_store plans;
        check(memories.open("", error) && plans.open("", error), error);
        auto resources = make_agent_resource_store({"in-memory", "", "in-memory", ""}, error); check(bool(resources), error);
        seed(root, memories, plans, *resources, 33);
    }
#ifdef LLAMA_MEMORY_USE_COZO
    {
        common_memory_cozo_store memories; common_plan_cozo_store plans;
        check(memories.open((root / "memories.cozo").string(), error) && plans.open((root / "plans.cozo").string(), error), error);
        auto resources = make_agent_resource_store({"fs", (root / "blobs").string(), "cozo", (root / "resources.cozo").string()}, error);
        check(bool(resources), error); seed(root, memories, plans, *resources);
    }
    {
        common_memory_cozo_store memories; common_plan_cozo_store plans;
        check(memories.open((root / "memories.cozo").string(), error) && plans.open((root / "plans.cozo").string(), error), error);
        auto resources = make_agent_resource_store({"fs", (root / "blobs").string(), "cozo", (root / "resources.cozo").string()}, error); check(bool(resources), error);
        std::vector<common_agent_template_library_config> configs = {{"fixture", (root / "package.json").string(), "project", "test", "allowed"}};
        agent_mcp_skill_catalog catalog;
        check(agent_mcp_load_library_skills(configs, memories, plans, *resources, caller("allowed"), nullptr, catalog, error) && catalog.skills.size() == 1, "Cozo restart lost verified export");
    }
#else
    check(!persist, "Cozo is required for transport smoke seeding");
#endif
    if (!persist) fs::remove_all(root);
    std::cout << "MCP Skills contracts and read-only restart checks passed\n";
}
