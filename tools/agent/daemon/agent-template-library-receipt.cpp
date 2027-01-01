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
namespace agent_template_library_detail {
common_agent_bootstrap_config installation(const common_agent_template_library_manifest & m) {
    common_agent_bootstrap_config c;
    c.namespace_id=m.level=="host"?"llama-agent-host":m.namespace_id;
    c.session_id="bootstrap";c.project_id=m.project_id;c.now=std::time(nullptr);
    c.definition_prefix=m.definition_prefix;return c;
}
bool project_package(const common_agent_bootstrap_package & source,
        const common_agent_template_library_manifest & manifest,common_memory_store & memories,
        common_plan_store & plans,std::string & text,std::string & error) {
    auto result=source;
    for(auto & b:result.blueprints){
        auto p=plans.get(manifest.definition_prefix+"blueprint:"+b.id,error);
        if(!p || p->kind!=common_plan_kind::blueprint){error="library blueprint is missing: "+b.id;return false;}
        b.source_revision=p->source_revision;b.selection_description=p->selection_description;
        b.purpose=p->purpose;b.goal=p->goal;b.success_criteria=p->success_criteria;b.steps=p->steps;
        b.required_capabilities=p->required_capabilities;b.constraints=p->constraints;b.assumptions=p->assumptions;
        b.workflow_policy=p->workflow_policy;b.procedure_refs=p->procedure_refs;
        b.workflow_bindings=p->workflow_bindings;b.next_action=p->next_action;
        const auto c=installation(manifest);
        if(p->namespace_id!=c.namespace_id || p->project_id!=c.project_id){error="library blueprint owner changed";return false;}
    }
    for(auto & w:result.workflows){
        auto p=plans.get(manifest.definition_prefix+"workflow:"+w.id,error);
        const auto c=installation(manifest);
        if(!p || p->kind!=common_plan_kind::workflow || !p->workflow_definition ||
                p->namespace_id!=c.namespace_id || p->project_id!=c.project_id){error="library workflow is missing or has another owner";return false;}
        w.source_revision=p->source_revision;w.definition=*p->workflow_definition;
    }
    for(auto & d:result.procedures){
        auto p=memories.get(manifest.definition_prefix+"procedure:"+d.id,error);
        const auto c=installation(manifest);
        if(!p || p->kind!=common_memory_kind::procedure || p->namespace_id!=c.namespace_id ||
                p->project_id!=c.project_id){error="library procedure is missing or has another owner";return false;}
        d.content=p->content;d.summary=p->summary;d.importance=p->importance;d.confidence=p->confidence;
    }
    return common_agent_package_to_json(result,text,error,false);
}
bool verify(const common_agent_bootstrap_package & package,const common_agent_template_library_manifest & manifest,
        common_memory_store & memories,common_plan_store & plans,std::string & error){
    std::set<std::pair<std::string, std::string>> workflow_identities;
    for (const auto & item : package.workflows) {
        if (!workflow_identities.emplace(item.definition.workflow_ref, item.definition.workflow_revision).second) {
            error = "library contains ambiguous workflow reference and revision";
            return false;
        }
    }
    std::map<std::string, std::string> blueprints;
    std::set<std::string> workflows, procedures;
    for (const auto & item : package.blueprints) blueprints[item.id] = manifest.definition_prefix + "blueprint:" + item.id;
    for (const auto & item : package.workflows) workflows.insert(manifest.definition_prefix + "workflow:" + item.id);
    for (const auto & item : package.procedures) procedures.insert(manifest.definition_prefix + "procedure:" + item.id);
    if (blueprints != manifest.blueprints || workflows != manifest.workflows || procedures != manifest.procedures ||
            package.name != manifest.package_name || package.version != manifest.package_version) {
        error = "library receipt membership does not match its package";
        return false;
    }
    for (const auto & blueprint : package.blueprints) {
        for (const auto & binding : blueprint.workflow_bindings) {
            if (!workflow_identities.count({binding.workflow_ref, binding.workflow_revision})) {
                error = "library workflow binding is unavailable in its package";
                return false;
            }
        }
        if (blueprint.phase_review_required || !blueprint.supersedes_blueprints.empty()) {
            auto plan = plans.get(manifest.definition_prefix + "blueprint:" + blueprint.id, error);
            if (!plan) { error = "library blueprint is missing"; return false; }
            plan->phase_review_required = blueprint.phase_review_required;
            plan->supersedes_blueprints = blueprint.supersedes_blueprints;
            if (!common_plan_validate_blueprint(*plan, {}, error)) return false;
        }
    }
    std::string expected, actual;
    if (!common_agent_package_to_json(common_agent_bootstrap_package_defaults(package), expected, error, false) ||
            !project_package(package, manifest, memories, plans, actual, error)) return false;
    if(actual!=expected){
        error="immutable library definitions differ from their package receipt";
        const auto differences = json::diff(json::parse(expected), json::parse(actual));
        // Report the first differing field, not stored source or user content.
        if (!differences.empty()) error += " at " + differences.front().value("path", std::string{});
        return false;
    }
    return true;
}
std::string fingerprint(const common_agent_template_library_config & c,const std::string & canonical){
    const auto payload=json{{"level",c.level},{"namespace_id",c.namespace_id},{"project_id",c.project_id},
        {"package",json::parse(canonical)}}.dump();return hash_sha256_hex(payload.data(),payload.size());
}

bool decode_receipt_package(const json & envelope,
        const common_agent_template_library_config & config,
        const common_agent_template_library_manifest & manifest,
        verified_library_package & result, std::string & error) {
    if (!common_agent_package_parse_json(envelope["package"].dump(), result.package, error) ||
            !common_agent_package_to_json(result.package, result.canonical, error, false)) return false;
    return fingerprint(config, result.canonical) == manifest.fingerprint;
}

}
