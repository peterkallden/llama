#include "agent-mcp-skills.h"
#include "agent/agent-package-json.h"
#include "hash/hash.h"
#include "common/base64.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace {
constexpr size_t max_files = 512;
constexpr size_t max_bytes = 16 * 1024 * 1024;
constexpr size_t page_size = 32;
const char * renderer_version = "method-skills-v3";
std::string digest(const std::string & bytes) { return hash_sha256_hex(bytes.data(), bytes.size()); }
std::string label(const std::string & id) {
    std::string out;
    for (unsigned char ch : id) {
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) out += char(ch);
        else if (!out.empty() && out.back() != '-') out += '-';
        if (out.size() == 32) break;
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "method" : out;
}
bool nonempty(const std::string & text) {
    return text.find_first_not_of(" \t\r\n") != std::string::npos;
}
std::string mime(const std::string & uri) {
    const auto extension=uri.substr(uri.find_last_of('.')==std::string::npos ? uri.size() : uri.find_last_of('.'));
    if(extension==".json")return "application/json";
    if(extension==".md")return "text/markdown";
    if(extension==".txt" || extension==".py" || extension==".sh" || extension==".js" || extension==".yaml" || extension==".yml" || extension==".csv")return "text/plain";
    return "application/octet-stream";
}
bool render(const common_agent_bootstrap_package & package,
        const common_agent_template_library_manifest & library,
        const common_agent_bootstrap_blueprint & blueprint, agent_mcp_skill_export & out, std::string & error) {
    const auto description = nonempty(blueprint.selection_description) ? blueprint.selection_description :
        nonempty(blueprint.purpose) ? blueprint.purpose : blueprint.goal;
    if (!nonempty(description) || description.size() > 1024) { error = "blueprint description is empty or exceeds 1024 bytes"; return false; }
    const auto name = label(blueprint.id) + "-" + digest(library.library_id + ":" + blueprint.id).substr(0, 12);
    std::map<std::string, std::string> files;
    std::ostringstream text;
    text << "---\nname: " << name << "\ndescription: " << agent_mcp_json(description).dump() << "\n---\n\n";
    text << "# " << blueprint.id << "\n\n" << blueprint.purpose << "\n\n## Goal\n\n" << blueprint.goal;
    text << "\n\n## Success criteria\n\n" << blueprint.success_criteria;
    text << "\n\n## Constraints\n\n";
    for (const auto & item : blueprint.constraints) text << "- " << item.description << (item.hard ? " (required)" : "") << '\n';
    text << "\n## Assumptions\n\n";
    for (const auto & item : blueprint.assumptions) text << "- " << item.statement << '\n';
    text << "\n## Capability prerequisites\n\n";
    for (const auto & item : blueprint.required_capabilities) text << "- " << item << '\n';
    text << "\n## Execution\n\nFor agent execution use `delegate_task` with `blueprint_ref`: `"
         << library.library_id << ":" << blueprint.id << "`. Supply the requested task separately.\n";
    text << "\nReading this method does not grant capabilities or execute a workflow.\n\n## Steps\n\n";
    for (const auto & item : blueprint.steps) text << "- " << item.title << ": " << item.objective << '\n';
    const agent_mcp_json * imported=nullptr;
    for(const auto & bundle:package.skill_bundles) if(bundle["id"]==blueprint.id) imported=&bundle;
    if(imported) {
        text << "\n## Imported files\n\nUse `skill.files` or `skill.file.open` with `skill_version`: `"
             << library.definition_prefix << "blueprint:" << blueprint.id << "`.\n"
             << "Read the [original skill instructions](source/SKILL.md); relative links stay within source/.\n";
        for(const auto & file:(*imported)["files"])
            files["source/"+file["path"].get<std::string>()]=base64::decode(file["content_base64"].get<std::string>());
    }
    text << "\n## Procedures\n\n";
    if(!imported) for (const auto & ref : blueprint.procedure_refs) {
        const auto procedure = std::find_if(package.procedures.begin(), package.procedures.end(),
            [&](const auto & item) { return item.id == ref || library.definition_prefix + "procedure:" + item.id == ref; });
        if (procedure == package.procedures.end()) { error = "missing procedure dependency"; return false; }
        const auto path = "procedures/" + digest(procedure->id) + ".md";
        files[path] = procedure->content;
        text << "- [" << procedure->id << "](" << path << ")\n";
    }
    text << "\n## Workflows\n\n";
    for (const auto & binding : blueprint.workflow_bindings) {
        const auto workflow = std::find_if(package.workflows.begin(), package.workflows.end(), [&](const auto & item) {
            return item.definition.workflow_ref == binding.workflow_ref && item.definition.workflow_revision == binding.workflow_revision;
        });
        if (workflow == package.workflows.end()) { error = "missing workflow dependency"; return false; }
        text << "Required capabilities for " << binding.workflow_ref << ":";
        for (const auto & capability : workflow->definition.required_capabilities) text << " " << capability;
        text << "\n\n";
    }
    std::string canonical;
    if (!common_agent_package_to_json(package, canonical, error, false)) return false;
    const auto source = agent_mcp_json::parse(canonical);
    // Include the package's complete workflow closure and artifact profiles, using its canonical schema.
    if (!blueprint.workflow_bindings.empty()) {
        for (const auto & workflow : package.workflows) {
            for (const auto & link : workflow.definition.continuation_links) {
                if (std::none_of(package.workflows.begin(), package.workflows.end(), [&](const auto & item) {
                        return item.definition.workflow_ref == link.target_workflow_ref &&
                            (link.target_workflow_revision.empty() || item.definition.workflow_revision == link.target_workflow_revision); })) {
                    error = "missing continuation link dependency"; return false;
                }
            }
            for (const auto & ref : workflow.definition.continuation_workflow_targets) {
                if (std::none_of(package.workflows.begin(), package.workflows.end(), [&](const auto & item) {
                        return item.definition.workflow_ref == ref; })) { error = "missing continuation dependency"; return false; }
            }
        }
        for (const auto & workflow : source["workflows"]) {
            const auto path = "workflows/" + digest(workflow["id"].get<std::string>()) + ".json";
            files[path] = workflow.dump(2) + "\n";
            text << "- [" << workflow["id"].get<std::string>() << "](" << path << ")\n";
        }
        for (const auto & profile : source["artifact_profiles"]) {
            files["artifacts/" + digest(profile["id"].get<std::string>()) + ".json"] = profile.dump(2) + "\n";
        }
    }
    if(!imported) {
        files["package.json"] = canonical + "\n";
        text << "\nSee [canonical package definitions](package.json) for exact workflow bindings, revisions and prerequisites.\n";
    }
    files["SKILL.md"] = text.str();
    if (files.size() > (imported ? max_files+16 : max_files)) { error = "skill export exceeds 512 files"; return false; }
    const size_t export_budget=imported ? max_bytes+64*1024 : max_bytes;
    size_t bytes = 0;
    agent_mcp_json closure = {{"renderer", renderer_version}, {"library", library.library_id},
        {"source", library.fingerprint}, {"files", agent_mcp_json::array()}};
    for (const auto & item : files) {
        if (item.second.size() > export_budget - bytes) { error = "skill export exceeds 16 MiB"; return false; }
        bytes += item.second.size();
        closure["files"].push_back({{"path", item.first}, {"digest", digest(item.second)}, {"size", item.second.size()}});
    }
    const auto revision = digest(closure.dump());
    const auto root = "skill://method/" + revision + "/" + name + "/";
    out.manifest = {{"uri", root + "SKILL.md"}, {"frontmatter", {{"name", name}, {"description", description}}},
        {"resources", agent_mcp_json::array()}};
    for (const auto & item : files) {
        const auto uri = root + item.first;
        out.files.emplace(uri, item.second);
        out.manifest["resources"].push_back({{"uri", uri}, {"digest", "sha256:" + digest(item.second)}, {"size", item.second.size()}});
    }
    return true;
}
}

void agent_mcp_project_skills(const common_agent_template_library_snapshot & snapshot,
        const std::map<std::string, common_agent_bootstrap_package> & packages,
        const agent_mcp_caller_policy & policy, agent_mcp_skill_catalog & catalog,
        std::vector<std::string> & diagnostics) {
    catalog = {};
    for (const auto & library : snapshot.revisions) {
        if (!library.current || !common_agent_template_library_available(library, policy.namespace_id, policy.project_id)) continue;
        const auto package = packages.find(library.library_id);
        if (package == packages.end()) { diagnostics.push_back(library.library_id + ": verified package missing"); continue; }
        for (const auto & blueprint : package->second.blueprints) {
            const auto id = library.blueprints.find(blueprint.id);
            if (id == library.blueprints.end() || !snapshot.definitions.count(id->second)) {
                diagnostics.push_back(library.library_id + ": blueprint definition missing"); continue;
            }
            agent_mcp_skill_export skill;
            std::string error;
            if (render(package->second, library, blueprint, skill, error)) catalog.skills.push_back(std::move(skill));
            else diagnostics.push_back(library.library_id + ":" + blueprint.id + ": " + error);
        }
    }
    std::sort(catalog.skills.begin(), catalog.skills.end(), [](const auto & a, const auto & b) { return a.manifest["uri"] < b.manifest["uri"]; });
    agent_mcp_json identity = {{"caller", policy.caller_id}, {"namespace", policy.namespace_id}, {"project", policy.project_id},
        {"profile", policy.tool_profile}, {"skills", agent_mcp_json::array()}};
    identity["libraries"] = agent_mcp_json::array();
    for (const auto & library : snapshot.revisions)
        if (library.current && common_agent_template_library_available(library, policy.namespace_id, policy.project_id))
            identity["libraries"].push_back(library.library_id + ":" + library.fingerprint);
    std::sort(identity["libraries"].begin(), identity["libraries"].end());
    for (const auto & skill : catalog.skills) identity["skills"].push_back(skill.manifest);
    catalog.revision = digest(identity.dump());
}

bool agent_mcp_skill_catalog::list(const agent_mcp_json & params, agent_mcp_json & result, std::string & error) const {
    size_t offset = 0;
    if (params.contains("cursor")) {
        if (!params["cursor"].is_string()) { error = "invalid skill cursor"; return false; }
        const auto cursor = agent_mcp_json::parse(params["cursor"].get<std::string>(), nullptr, false);
        if (!cursor.is_object() || !cursor.contains("revision") || cursor["revision"] != revision ||
                !cursor.contains("offset") || !cursor["offset"].is_number_unsigned()) { error = "skill listing changed or cursor is invalid; restart listing"; return false; }
        offset = cursor["offset"].get<size_t>();
        if (offset > skills.size()) { error = "invalid skill cursor offset"; return false; }
    }
    result = {{"skills", agent_mcp_json::array()}};
    size_t end = offset, bytes = 0;
    while (end < skills.size() && end - offset < page_size) {
        const auto size = skills[end].manifest.dump().size();
        if (end > offset && bytes + size > 256 * 1024) break;
        result["skills"].push_back(skills[end].manifest); bytes += size; ++end;
    }
    if (end < skills.size()) result["nextCursor"] = agent_mcp_json{{"revision", revision}, {"offset", end}}.dump();
    return true;
}
bool agent_mcp_skill_catalog::get(const std::string & uri, agent_mcp_json & result, std::string & error) const {
    for (const auto & skill : skills) if (skill.manifest["uri"] == uri) { result = {{"skill", skill.manifest}}; return true; }
    error = "skill is unavailable"; return false;
}
bool agent_mcp_skill_catalog::read(const std::string & uri, agent_mcp_json & result, std::string & error) const {
    for (const auto & skill : skills) {
        const auto found = skill.files.find(uri);
        if (found != skill.files.end()) {
            auto content=agent_mcp_json{{"uri",uri},{"mimeType",mime(uri)}};
            if(mime(uri)=="application/octet-stream") content["blob"]=base64::encode(found->second);
            else {
                try { (void)agent_mcp_json(found->second).dump();content["text"]=found->second; }
                catch(const agent_mcp_json::type_error &) {content["blob"]=base64::encode(found->second);}
            }
            result={{"contents",agent_mcp_json::array({content})}};
            return true;
        }
    }
    error = "skill resource is unavailable"; return false;
}
void agent_mcp_skill_catalog::append_resources(agent_mcp_json & result) const {
    if (!result.contains("resources")) result["resources"] = agent_mcp_json::array();
    for (const auto & skill : skills) for (const auto & file : skill.files) {
        result["resources"].push_back({{"uri", file.first}, {"name", file.first.substr(file.first.rfind('/') + 1)}, {"mimeType", mime(file.first)}});
    }
}
