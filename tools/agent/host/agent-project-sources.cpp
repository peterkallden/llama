#include "agent-project-sources.h"
#include "hash/hash.h"
#include "agent/sandbox/development-spec.h"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <map>

namespace {
using json = agent_project_source_json;
const char * host_namespace = "__llama_agent_host_sources__";
std::string digest(const std::string & text) { return hash_sha256_hex(text.data(), text.size()); }
agent_resource_read_authority authority(const common_agent_scope & scope) {
    agent_resource_read_authority result;
    result.namespace_id = host_namespace;
    result.project_id = digest(json::array({scope.namespace_id, scope.project_id}).dump());
    result.session_id = "host";
    return result;
}
json load(agent_resource_store & store, const common_agent_scope & scope) {
    auto result = json{{"schema", "project-sources.v1"}, {"revision", 0}, {"sources", json::array()},
        {"proposals", json::array()}, {"default_source", ""}};
    std::vector<agent_resource_descriptor> records;
    std::string error;
    const auto auth = authority(scope);
    if (!store.list(auth, records, error)) throw std::runtime_error("Source registry cannot be read.");
    uint64_t latest_revision = 0;
    const agent_resource_descriptor * latest = nullptr;
    std::map<uint64_t, std::string> publications;
    for (const auto & record : records) {
        constexpr const char * prefix = "project-sources-r";
        if (record.name.rfind(prefix, 0) != 0 || record.name.size() < 23 || record.name.substr(record.name.size() - 5) != ".json") continue;
        const auto number = record.name.substr(17, record.name.size() - 22);
        if (number.empty() || number.size() > 20 || !std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; }))
            throw std::runtime_error("Invalid source registry revision name.");
        const auto revision = std::stoull(number);
        const auto inserted = publications.emplace(revision, record.sha256);
        if (!inserted.second && inserted.first->second != record.sha256)
            throw std::runtime_error("Conflicting source registry publications require host review.");
        if (revision > latest_revision) { latest_revision = revision; latest = &record; }
    }
    if (latest) {
        std::string text;
        if (!store.read_text(latest->uri, auth, 1024 * 1024, text, error)) throw std::runtime_error("Source registry record cannot be read.");
        result = json::parse(text);
        if (result.value("schema", "") != "project-sources.v1" || result.at("revision") != latest_revision)
            throw std::runtime_error("Source registry schema or revision mismatch.");
    }
    return result;
}
void save(agent_resource_store & store, const common_agent_scope & scope, json & state) {
    state["revision"] = state.at("revision").get<uint64_t>() + 1;
    const auto auth = authority(scope);
    agent_resource_put_request put;
    put.name = "project-sources-r" + std::to_string(state.at("revision").get<uint64_t>()) + ".json";
    put.mime_type = "application/json";
    put.text = state.dump();
    if (put.text.size() > 1024 * 1024) throw std::runtime_error("Source registry size limit reached.");
    put.namespace_id = auth.namespace_id; put.project_id = auth.project_id; put.session_id = "host";
    put.scope = common_runtime_resource_scope::project;
    put.source_provider = "host.project-sources";
    agent_resource_descriptor record;
    std::string error;
    if (!store.put_text(put, record, error)) throw std::runtime_error("Source registry publication failed.");
}
std::string canonical_directory(const std::string & text) {
    std::error_code ec;
    auto path = std::filesystem::canonical(std::filesystem::u8path(text), ec);
    if (ec || !std::filesystem::is_directory(path, ec) || ec) throw std::runtime_error("Source root must be an existing directory.");
    return path.string();
}
json validate_source(const json & input) {
    if (!input.is_object() || input.dump().size() > 16384) throw std::runtime_error("Invalid or oversized source description.");
    const auto name = input.at("name").get<std::string>();
    const auto root = input.at("root").get<std::string>();
    const auto kind = input.value("kind", std::string("git"));
    if (name.empty() || name.size() > 120 || root.empty() || root.size() > 4096 ||
            root.find('\0') != std::string::npos || (kind != "git" && kind != "directory"))
        throw std::runtime_error("Invalid source name, root or kind.");
    json profiles = input.value("profiles", json::array());
    if (!profiles.is_array() || profiles.size() > 8) throw std::runtime_error("Invalid source profiles.");
    std::vector<std::string> ids;
    for (auto & profile : profiles) {
        const auto id = profile.at("id").get<std::string>();
        const auto server = profile.value("server", std::string("clangd"));
        const auto field = server == "clangd" ? "compile_commands" : "project_file";
        if (server != "clangd" && server != "rust-analyzer" && server != "csharp-ls") throw std::runtime_error("Unsupported analysis server.");
        const auto database = profile.at(field).get<std::string>();
        if (id.empty() || id.size() > 64 || database.empty() || database.size() > 4096 || database.find('\0') != std::string::npos ||
                std::find(ids.begin(), ids.end(), id) != ids.end()) throw std::runtime_error("Invalid or duplicate analysis profile.");
        ids.push_back(id);
        profile = {{"id", id}, {field, database}};
        if (server != "clangd") profile["server"] = server;
    }
    const auto development = input.value("development_profiles", std::vector<std::string>{});
    if (development.size() > 32 || std::any_of(development.begin(), development.end(), [](const auto & id) { return id.empty() || id.size() > 128; }))
        throw std::runtime_error("Invalid development profile references.");
    json specs=input.value("development_specs",json::array());
    if (!specs.is_array() || specs.size()>16) throw std::runtime_error("Invalid development specifications");
    std::vector<std::string> spec_ids;
    for (auto & spec : specs) {
        spec=common_development_spec::validate(spec);
        const auto id=spec.at("id").get<std::string>();
        if (std::find(spec_ids.begin(),spec_ids.end(),id)!=spec_ids.end() || std::find(development.begin(),development.end(),id)!=development.end()) throw std::runtime_error("Duplicate development profile identity");
        spec_ids.push_back(id);
    }
    return {{"development_specs", specs},{"name", name}, {"root", root}, {"kind", kind}, {"writable", input.value("writable", false)},
        {"profiles", profiles}, {"development_profiles", development}};
}
void validate_activation(json & source) {
    source["root"] = canonical_directory(source.at("root").get<std::string>());
    const auto root = std::filesystem::u8path(source.at("root").get<std::string>());
    if (source.at("kind") == "git" && !std::filesystem::exists(root / ".git")) throw std::runtime_error("Git source root must be a working-tree root.");
    for (auto & spec : source["development_specs"]) {
        const auto hash=common_development_spec::manifest_hash(source.at("root"),spec.at("unit"));
        if (spec.contains("manifest_sha256") && spec["manifest_sha256"]!=hash) throw std::runtime_error("Unit manifest changed; submit a new profile proposal");
        spec["manifest_sha256"]=hash;
    }
    for (auto & profile : source["profiles"]) {
        const bool clangd = profile.value("server", std::string("clangd")) == "clangd";
        const auto field = clangd ? "compile_commands" : "project_file";
        auto path = std::filesystem::u8path(profile.at(field).get<std::string>());
        if (path.is_relative()) path = root / path;
        std::error_code ec;
        path = std::filesystem::canonical(path, ec);
        if (ec || !std::filesystem::is_regular_file(path, ec) || ec) throw std::runtime_error("Compilation database must be an existing file.");
        if (!clangd) {
            const auto relative = path.lexically_relative(root);
            if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") throw std::runtime_error("Project file is outside the authorized source.");
            const auto name = path.filename().string(), extension = path.extension().string();
            if (profile["server"] == "rust-analyzer" ? name != "Cargo.toml" :
                    extension != ".sln" && extension != ".slnx" && extension != ".csproj") throw std::runtime_error("Invalid language-server project file.");
        }
        profile[field] = path.string();
    }
}
}

agent_project_sources & agent_project_sources::instance() { static agent_project_sources service; return service; }
json agent_project_sources::execute(agent_resource_store & store, const common_agent_scope & scope, const json & request, bool approval_authority) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (scope.namespace_id.empty() || scope.project_id.empty() || scope.namespace_id == host_namespace) throw std::runtime_error("A valid project scope is required.");
    auto state = load(store, scope);
    const auto operation = request.value("operation", std::string("list"));
    if (operation == "list") return state;
    if (operation == "propose_development") {
        const auto id=request.at("source_id").get<std::string>();
        for (const auto & source : state["sources"]) if (source.at("source_id")==id) {
            auto updated=source;updated.erase("source_id");
            auto specs=updated.value("development_specs",json::array());
            const auto spec=common_development_spec::validate(request.at("spec"));
            specs.erase(std::remove_if(specs.begin(),specs.end(),[&](const auto & item){return item.at("id")==spec.at("id");}),specs.end());
            for(auto & item : specs) item.erase("manifest_sha256");
            specs.push_back(spec);updated["development_specs"]=specs;
            updated=validate_source(updated);validate_activation(updated);
            if(state["proposals"].size()>=64) throw std::runtime_error("Source proposal limit reached");
            const auto proposal="proposal-"+digest(json::array({scope.namespace_id,scope.project_id,state["revision"],updated}).dump());
            state["proposals"].push_back({{"id",proposal},{"source",updated},{"replaces_source",id}});
            save(store,scope,state);
            return {{"proposal_id",proposal},{"revision",state["revision"]},{"status","pending_approval"},{"source",updated}};
        }
        throw std::runtime_error("Source is unavailable in this project");
    }
    if (operation == "propose") {
        if (state["proposals"].size() >= 64) throw std::runtime_error("Source proposal limit reached.");
        auto source = validate_source(request.at("source"));
        if (!source["development_specs"].empty()) throw std::runtime_error("Register the source before proposing development profiles");
        validate_activation(source);
        const auto material = json::array({scope.namespace_id, scope.project_id, state["revision"], source}).dump();
        const auto id = "proposal-" + digest(material);
        state["proposals"].push_back({{"id", id}, {"source", source}});
        save(store, scope, state);
        return {{"proposal_id", id}, {"revision", state["revision"]}, {"status", "pending_approval"}, {"source", source}};
    }
    if (!approval_authority) throw std::runtime_error("Explicit first-party approval is required.");
    if (request.at("expected_revision") != state["revision"]) throw std::runtime_error("Source registry revision conflict; review the current proposal again.");
    if (operation == "approve" || operation == "reject") {
        const auto id = request.at("proposal_id").get<std::string>();
        auto & proposals = state["proposals"];
        const auto it = std::find_if(proposals.begin(), proposals.end(), [&](const auto & item) { return item.at("id") == id; });
        if (it == proposals.end()) throw std::runtime_error("Source proposal is unavailable.");
        if (operation == "approve") {
            if (!it->contains("replaces_source") && state["sources"].size() >= 64) throw std::runtime_error("Project source limit reached.");
            auto source = it->at("source");
            auto validated = source;
            validate_activation(validated);
            if (validated != source) throw std::runtime_error("Source location changed since proposal; submit and review a new proposal.");
            if (it->contains("replaces_source")) {
                auto existing=std::find_if(state["sources"].begin(),state["sources"].end(),[&](const auto & item){return item.at("source_id")==it->at("replaces_source");});
                if(existing==state["sources"].end()) throw std::runtime_error("Source was revoked");
                source["source_id"]=it->at("replaces_source"); *existing=source;
            } else {
                source["source_id"] = "source-" + digest(json::array({scope.namespace_id, scope.project_id, id}).dump());
                state["sources"].push_back(source);
            }
            if (state["sources"].size() == 1) state["default_source"] = source["source_id"];
        }
        proposals.erase(it);
    } else if (operation == "remove" || operation == "set_default") {
        const auto id = request.at("source_id").get<std::string>();
        auto & sources = state["sources"];
        const auto it = std::find_if(sources.begin(), sources.end(), [&](const auto & item) { return item.at("source_id") == id; });
        if (it == sources.end()) throw std::runtime_error("Source is unavailable in this project.");
        if (operation == "set_default") state["default_source"] = id;
        else { sources.erase(it); if (state["default_source"] == id) state["default_source"] = ""; }
    } else throw std::runtime_error("Unknown source administration operation.");
    save(store, scope, state);
    return state;
}
json agent_project_sources::resolve(agent_resource_store & store, const common_agent_scope & scope, const std::string & source_id, const std::string & profile) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (scope.namespace_id.empty() || scope.project_id.empty() || scope.namespace_id == host_namespace) throw std::runtime_error("A valid project scope is required.");
    const auto state = load(store, scope);
    auto selected = source_id.empty() ? state.value("default_source", std::string{}) : source_id;
    if (selected.empty() && state["sources"].size() == 1) selected = state["sources"][0]["source_id"];
    for (const auto & source : state["sources"]) {
        if (source["source_id"] != selected) continue;
        auto result = source;
        const auto root = source.at("root").get<std::string>();
        if (canonical_directory(root) != root) throw std::runtime_error("Source root changed; registration must be reviewed again.");
        result["registry_revision"] = state["revision"];
        result["analysis_profile"] = nullptr;
        const auto & profiles = source.at("profiles");
        if (!profile.empty() || profiles.size() == 1) {
            const auto wanted = profile.empty() ? profiles[0].at("id").get<std::string>() : profile;
            for (const auto & entry : profiles) if (entry["id"] == wanted) result["analysis_profile"] = entry;
            if (result["analysis_profile"].is_null()) throw std::runtime_error("Analysis profile is unavailable for this source.");
        }
        return result;
    }
    throw std::runtime_error(selected.empty() ? "No default source; list project.sources.list and select a source_id." : "Source is unavailable in this project.");
}
