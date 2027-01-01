#include "agent-template-library.h"
#include "agent-template-library-receipt.h"
#include "../host/agent-skill-conversion.h"
#include "agent/agent-package-json.h"
#include "plan/plan-blueprint.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "hash/hash.h"
#include <fstream>
#include <sstream>
#include <ctime>
#include <algorithm>

using json=nlohmann::ordered_json;
using namespace agent_template_library_detail;

namespace {
bool prepare_package(const common_agent_template_library_config & config, const agent_skill_describer & describe,
        common_agent_bootstrap_package & package, std::string & canonical, std::string & error) {
    std::string input;
    if(config.format=="skills") {
        if(!agent_convert_skill_directory(config.package,config.id,input,error,config.exclude))return false;
    } else {
        std::ifstream file(config.package,std::ios::binary);if(!file){error="cannot read template library package: "+config.id;return false;}
        file.seekg(0, std::ios::end);
        const auto length = file.tellg();
        if (length < 0 || static_cast<uint64_t>(length) > max_package_bytes) {
            error="template library package exceeds limit or cannot be sized"; return false;
        }
        file.seekg(0);
        input.resize(static_cast<size_t>(length));
        if (!input.empty() && !file.read(input.data(), static_cast<std::streamsize>(input.size()))) {
            error="template library package read failed"; return false;
        }
    }
    if(input.size()>max_package_bytes){error="template library package exceeds limit";return false;}
    if(!common_agent_package_parse_json(input,package,error))return false;
    if(config.format=="skills" && describe && !describe(package,error)) return false;
    if(!common_agent_package_to_json(package,canonical,error,false))return false;
    if (canonical.size() > max_package_bytes) { error="normalized library package exceeds limit"; return false; }
    return true;
}

common_agent_template_library_manifest make_manifest(const common_agent_template_library_config & config,
        const common_agent_bootstrap_package & package, const std::string & canonical) {
    common_agent_template_library_manifest m;m.library_id=config.id;m.level=config.level;
    m.namespace_id=config.namespace_id;m.project_id=config.project_id;m.package_name=package.name;m.package_version=package.version;
    m.fingerprint=fingerprint(config,canonical);m.definition_prefix="library:"+config.id+":"+m.fingerprint+":";
    for(const auto & b:package.blueprints)m.blueprints[b.id]=m.definition_prefix+"blueprint:"+b.id;
    for(const auto & w:package.workflows)m.workflows.insert(m.definition_prefix+"workflow:"+w.id);
    for(const auto & p:package.procedures)m.procedures.insert(m.definition_prefix+"procedure:"+p.id);
    return m;
}
} // namespace

bool load_agent_template_libraries(const std::vector<common_agent_template_library_config> & libraries,
        common_memory_store & memories,common_plan_store & plans,agent_resource_store & resources,
        common_agent_bootstrap_embedder embed,common_agent_template_library_snapshot & snapshot,
        std::vector<common_blueprint_candidate> & candidates,std::string & error,
    bool restore_fresh_ephemeral_definitions, agent_skill_describer describe){
    snapshot={};candidates.clear();error.clear();
    common_agent_template_library_snapshot staged;
    std::vector<common_blueprint_candidate> staged_candidates;
    agent_resource_read_authority authority;authority.namespace_id="llama-agent-host";authority.session_id="bootstrap";authority.now=std::time(nullptr);
    std::vector<agent_resource_descriptor> prior;
    if(!resources.list(authority,prior,error))return false;
    for(const auto & config:libraries){
        common_agent_bootstrap_package package;
        std::string canonical;
        if (!prepare_package(config, describe, package, canonical, error)) return false;
        auto m = make_manifest(config, package, canonical);
        common_agent_bootstrap_config c=installation(m);common_agent_bootstrap_result receipt;
        if(!common_agent_install_bootstrap_package(memories,plans,c,package,embed,receipt,error)||
                !receipt.rejected_items.empty()||!verify(package,m,memories,plans,error)){
            if(error.empty())error="template library import rejected a definition";return false;
        }
        bool found=false;
        for(const auto & resource:prior){
            if(resource.source_provider!="builtin.template-library"||resource.source_tool!="host-import")continue;
            std::string bytes;if(!resources.read_text(resource.uri,authority,max_receipt_bytes,bytes,error))return false;
            auto envelope=json::parse(bytes,nullptr,false);
            if(!envelope.is_object()||!envelope.contains("manifest")||!envelope.contains("package")){error="invalid host library receipt";return false;}
            common_agent_template_library_manifest historical;
            if(!common_agent_template_library_manifest_parse(envelope["manifest"].dump(),historical,error))return false;
            if(historical.library_id!=config.id || historical.level!=config.level || historical.namespace_id!=config.namespace_id || historical.project_id!=config.project_id)continue;
            verified_library_package retained;
            if (!decode_receipt_package(envelope, config, historical, retained, error)) {
                if(error.empty())error="historical library receipt failed verification";return false;
            }
            const auto & old = retained.package;
            // Resource receipts survive an in-memory daemon restart. Restore
            // only through the ordinary scoped installer, after validating the
            // receipt, and only when the caller opened both stores fresh.
            // Persistent/live stores must still expose missing definitions as
            // integrity failures, rather than silently repairing corruption.
            if (restore_fresh_ephemeral_definitions) {
                common_agent_bootstrap_result restored;
                if (!common_agent_install_bootstrap_package(memories,plans,installation(historical),
                        old,embed,restored,error) || !restored.rejected_items.empty()) {
                    if(error.empty())error="historical library restoration rejected a definition";
                    return false;
                }
            }
            if(!verify(old,historical,memories,plans,error)) return false;
            for(const auto & bundle:old.skill_bundles)
                staged.skill_bundles[historical.definition_prefix+"blueprint:"+bundle.id]=bundle;
            historical.resource_uri=resource.uri;historical.current=historical.fingerprint==m.fingerprint;
            if(historical.current){found=true;m.resource_uri=resource.uri;continue;}
            const bool duplicate=std::any_of(staged.revisions.begin(),staged.revisions.end(),[&](const auto & r){return r.library_id==historical.library_id&&r.fingerprint==historical.fingerprint;});
            if(!duplicate)staged.revisions.push_back(std::move(historical));
        }
        staged.excluded_skills[config.id]={config.exclude.begin(),config.exclude.end()};
        if(!found){
            agent_resource_put_request put;put.name="Template library "+config.id+" "+package.version;
            put.mime_type="application/vnd.llama-agent.template-library+json";
            put.namespace_id=authority.namespace_id;put.session_id=authority.session_id;put.scope=common_runtime_resource_scope::session;
            put.source_provider="builtin.template-library";put.source_tool="host-import";put.created_at=authority.now;put.expires_at=0;
            put.text=json{{"manifest",json::parse(common_agent_template_library_manifest_json(m))},{"package",json::parse(canonical)}}.dump();
            agent_resource_descriptor stored;
            if(!resources.put_text(put,stored,error))return false;
            std::string reread;if(!resources.read_text(stored.uri,authority,max_receipt_bytes,reread,error)||reread!=put.text){error="library receipt readback failed";return false;}
            m.resource_uri=stored.uri;
        }
        for(const auto & b:m.blueprints){auto plan=plans.get(b.second,error);if(!plan)return false;staged_candidates.push_back(common_agent_template_candidate(config.id+":"+b.first,*plan));}
        for(const auto & bundle:package.skill_bundles)
            staged.skill_bundles[m.definition_prefix+"blueprint:"+bundle.id]=bundle;
        staged.revisions.push_back(std::move(m));
    }
    for(const auto & m:staged.revisions){
        for(const auto & b:m.blueprints){auto p=plans.get(b.second,error);if(!p)return false;staged.definitions.emplace(p->id,*p);}
        for(const auto & id:m.workflows){auto p=plans.get(id,error);if(!p)return false;staged.definitions.emplace(id,*p);}
        for(const auto & id:m.procedures){auto p=memories.get(id,error);if(!p)return false;staged.procedures.emplace(id,*p);}
    }
    snapshot=std::move(staged);candidates=std::move(staged_candidates);return true;
}

bool read_agent_template_libraries(
        const std::vector<common_agent_template_library_config> & libraries,
        common_memory_store & memories, common_plan_store & plans, agent_resource_store & resources,
        common_agent_template_library_snapshot & snapshot,
        std::map<std::string, common_agent_bootstrap_package> & packages,
        std::vector<std::string> & diagnostics,
        const common_agent_template_library_snapshot * verified) {
    snapshot = {}; packages.clear(); diagnostics.clear();
    agent_resource_read_authority authority;
    authority.namespace_id = "llama-agent-host"; authority.session_id = "bootstrap"; authority.now = std::time(nullptr);
    std::vector<agent_resource_descriptor> receipts;
    std::string error;
    if (!resources.list(authority, receipts, error)) {
        diagnostics.push_back("library receipts unavailable: " + error);
        return false;
    }
    for (const auto & config : libraries) {
        snapshot.excluded_skills[config.id]={config.exclude.begin(),config.exclude.end()};
        error.clear();
        std::string bytes;
        if(config.format=="skills") {
            const common_agent_template_library_manifest * current=nullptr;
            if(verified) for(const auto & revision:verified->revisions)
                if(revision.current && revision.library_id==config.id && revision.level==config.level &&
                    revision.namespace_id==config.namespace_id && revision.project_id==config.project_id) current=&revision;
            std::string receipt;
            if(!current || !resources.read_text(current->resource_uri,authority,max_receipt_bytes,receipt,error)) {
                diagnostics.push_back(config.id+": verified skill library unavailable");continue;
            }
            const auto envelope=json::parse(receipt,nullptr,false);
            if(!envelope.is_object() || !envelope.contains("package")) {
                diagnostics.push_back(config.id+": invalid skill receipt");continue;
            }
            bytes=envelope["package"].dump();
        } else {
        std::ifstream input(config.package, std::ios::binary | std::ios::ate);
        const auto size = input ? input.tellg() : std::streampos(-1);
        if (size < 0 || static_cast<uint64_t>(size) > max_package_bytes) {
            diagnostics.push_back(config.id + ": package unavailable or exceeds limit"); continue;
        }
        input.seekg(0);
        bytes.resize(static_cast<size_t>(size));
        if (!bytes.empty() && !input.read(bytes.data(), bytes.size())) {
            diagnostics.push_back(config.id + ": package read failed"); continue;
        }
        }
        common_agent_bootstrap_package package;
        std::string canonical;
        if (!common_agent_package_parse_json(bytes, package, error) ||
                !common_agent_package_to_json(package, canonical, error, false)) {
            diagnostics.push_back(config.id + ": " + error); continue;
        }
        const auto expected = fingerprint(config, canonical);
        bool found = false;
        for (const auto & descriptor : receipts) {
            if (descriptor.source_provider != "builtin.template-library" || descriptor.source_tool != "host-import") continue;
            if (!resources.read_text(descriptor.uri, authority, max_receipt_bytes, bytes, error)) continue;
            const auto receipt = json::parse(bytes, nullptr, false);
            common_agent_template_library_manifest manifest;
            if (!receipt.is_object() || !receipt.contains("manifest") || !receipt.contains("package") ||
                    !common_agent_template_library_manifest_parse(receipt["manifest"].dump(), manifest, error)) continue;
            if (manifest.library_id != config.id || manifest.level != config.level ||
                    manifest.namespace_id != config.namespace_id || manifest.project_id != config.project_id ||
                    manifest.fingerprint != expected) continue;
            verified_library_package retained;
            if (!decode_receipt_package(receipt, config, manifest, retained, error) || retained.canonical != canonical ||
                    (!verified && !verify(package, manifest, memories, plans, error))) continue;
            if (verified && std::none_of(verified->revisions.begin(), verified->revisions.end(), [&](const auto & active) {
                    return active.current && active.library_id == manifest.library_id && active.fingerprint == manifest.fingerprint &&
                        active.level == manifest.level && active.namespace_id == manifest.namespace_id && active.project_id == manifest.project_id;
                })) continue;
            common_agent_template_library_snapshot staged;
            bool complete = true;
            for (const auto & b : manifest.blueprints) {
                std::optional<common_plan_state> plan;
                if (verified) {
                    const auto cached = verified->definitions.find(b.second);
                    if (cached != verified->definitions.end()) plan = cached->second;
                } else plan = plans.get(b.second, error);
                if (!plan) { complete = false; break; }
                staged.definitions.emplace(plan->id, *plan);
            }
            for (const auto & id : manifest.workflows) {
                std::optional<common_plan_state> plan;
                if (verified) {
                    const auto cached = verified->definitions.find(id);
                    if (cached != verified->definitions.end()) plan = cached->second;
                } else plan = plans.get(id, error);
                if (!plan) { complete = false; break; }
                staged.definitions.emplace(plan->id, *plan);
            }
            for (const auto & id : manifest.procedures) {
                std::optional<common_memory_record> record;
                if (verified) {
                    const auto cached = verified->procedures.find(id);
                    if (cached != verified->procedures.end()) record = cached->second;
                } else record = memories.get(id, error);
                if (!record) { complete = false; break; }
                staged.procedures.emplace(id, *record);
            }
            if (!complete) continue;
            manifest.current = true; manifest.resource_uri = descriptor.uri;
            snapshot.revisions.push_back(manifest);
            snapshot.definitions.insert(staged.definitions.begin(), staged.definitions.end());
            snapshot.procedures.insert(staged.procedures.begin(), staged.procedures.end());
            packages.emplace(config.id, std::move(package)); found = true; break;
        }
        if (!found) diagnostics.push_back(config.id + ": no matching verified receipt" + (error.empty() ? "" : ": " + error));
    }
    return true;
}
