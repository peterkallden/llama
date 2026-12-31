#include "skill-adapters.h"
#include "agent/template-library.h"
#include "agent/sandbox/sandbox-host-config.h"
#include "agent/tooling/adapters/support/adapter-support.h"
#include "base64.hpp"
#include <algorithm>
#include <ctime>
#include <filesystem>

using json = nlohmann::ordered_json;
const json * common_resolve_skill_bundle(const common_native_tool_bindings & bindings,
        const json & arguments, std::string & revision, std::string & error) {
    const auto libraries=bindings.template_libraries;
    if(!libraries) {error="No imported skill library is available.";return nullptr;}
    std::string pinned;
    if(bindings.plan_store && bindings.plan_id && !bindings.plan_id->empty()) {
        const auto plan=bindings.plan_store->get(*bindings.plan_id,error);
        if(!error.empty())return nullptr;
        if(plan && plan->namespace_id==bindings.tool_scope.namespace_id && plan->project_id==bindings.tool_scope.project_id &&
            plan->session_id==bindings.tool_scope.session_id && plan->turn_id==bindings.tool_scope.turn_id) {
            const auto origin=plan->derived_from_plan_id.value_or(std::string{});
            if(libraries->skill_bundles.count(origin)) pinned=origin;
        }
    }
    revision=arguments.value("skill_version",pinned);
    if(revision.empty()) {error="Provide skill_version from the Skill manifest or activate its bound method.";return nullptr;}
    if(!pinned.empty() && revision!=pinned) {error="Skill revision differs from the active method's pinned revision.";return nullptr;}
    if(!libraries->permits(revision,bindings.tool_scope.namespace_id,bindings.tool_scope.project_id)) {
        error="Skill revision is unavailable in this caller scope.";return nullptr;
    }
    const auto found=libraries->skill_bundles.find(revision);
    if(found==libraries->skill_bundles.end()) {error="The method has no imported file bundle.";return nullptr;}
    return &found->second;
}
namespace {
std::string mime(const std::string & name) {
    const auto extension=std::filesystem::path(name).extension().string();
    if(extension==".md")return "text/markdown";
    if(extension==".json")return "application/json";
    if(extension==".pdf")return "application/pdf";
    if(extension==".png")return "image/png";
    if(extension==".jpg" || extension==".jpeg")return "image/jpeg";
    if(extension==".txt" || extension==".py" || extension==".sh" || extension==".js" ||
        extension==".csv" || extension==".yaml" || extension==".yml")return "text/plain";
    return "application/octet-stream";
}
common_tool_execution_result failure(const std::string & error) {
    return common_adapter_validation_failure("tool.skill.invalid",error,error);
}
}
bool common_try_register_skill_tool_adapter(const common_tool_definition & definition,
        const common_native_tool_bindings & bindings, common_tool_registry & registry,
        bool & installed, std::string & error) {
    if(definition.name!="skill.files" && definition.name!="skill.file.open")return false;
    installed=false;
    if(!bindings.template_libraries || bindings.template_libraries->skill_bundles.empty())return true;
    if(definition.name=="skill.file.open" && !bindings.resource_runtime.store)return true;
    installed=common_adapter_register_definition(definition,registry,[bindings,name=definition.name](const std::string & input){
        const auto args=json::parse(input);std::string revision,error;
        const auto bundle=common_resolve_skill_bundle(bindings,args,revision,error);
        if(!bundle)return failure(error);
        const auto & files=bundle->at("files");
        if(name=="skill.files") {
            const auto offset=std::min(args.value("offset",size_t(0)),files.size());
            const auto count=std::min(args.value("limit",size_t(32)),files.size()-offset);
            auto entries=json::array();
            for(size_t i=offset;i<offset+count;++i) {
                const auto & file=files[i];const auto path=file.at("path").get<std::string>();
                entries.push_back({{"path",path},{"sha256",file["sha256"]},{"mime_type",mime(path)},
                    {"bytes",base64::decode(file.at("content_base64").get<std::string>()).size()}});
            }
            auto profiles=json::array();
            if(bindings.skill_sandbox) for(const auto & profile:bindings.skill_sandbox->script_profiles)
                profiles.push_back({{"id",profile.first},{"execution_class",profile.second.execution_class},{"readiness","configured_not_probed"}});
            return common_adapter_success_json({{"skill_version",revision},{"files",entries},{"script_profiles",profiles},
                {"page",{{"offset",offset},{"total",files.size()},{"next_offset",offset+count<files.size() ? json(offset+count) : json(nullptr)}}}});
        }
        const auto path=args.at("path").get<std::string>();
        const auto found=std::find_if(files.begin(),files.end(),[&](const json & file){return file.at("path")==path;});
        if(found==files.end())return failure("Path is not a file in this skill revision. Use skill.files to list exact paths.");
        agent_resource_put_request put;put.name=std::filesystem::path(path).filename().string();
        put.mime_type=mime(path);put.bytes=base64::decode(found->at("content_base64").get<std::string>());
        put.bytes_are_authoritative=true;put.source_provider="builtin.skill";put.source_tool="skill.file.open";
        put.scope=bindings.tool_scope.project_id.empty() ? common_runtime_resource_scope::session : common_runtime_resource_scope::project;
        put.created_at=std::time(nullptr);
        put.lineage.derivation="skill-file:v1";
        put.metadata.purpose="imported_skill_file";put.metadata.content_hash="sha256:"+found->at("sha256").get<std::string>();
        apply_agent_resource_runtime(bindings.resource_runtime,put);
        agent_resource_descriptor descriptor;
        if(!bindings.resource_runtime.store->put_bytes(put,descriptor,error))return failure(error);
        auto result=common_adapter_success_json({{"skill_version",revision},{"path",path},{"sha256",found->at("sha256")},
            {"resource_ref",descriptor.uri},{"size_bytes",descriptor.size_bytes},{"mime_type",descriptor.mime_type}});
        result.resource_refs.push_back(descriptor);return result;
    },error);
    return true;
}
