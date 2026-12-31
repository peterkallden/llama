#include "skill-adapters.h"
#include "skill-invocation-snapshot.h"
#include "agent/interaction.h"
#include "agent/template-library.h"
#include "agent/sandbox/source-snapshot.h"
#include "agent/sandbox/sandbox-host-config.h"
#include "agent/tooling/adapters/support/adapter-support.h"
#include "base64.hpp"
#include "hash/hash.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>

namespace {
using json = nlohmann::ordered_json;
std::atomic<uint64_t> sequence{0};
std::string hash(const std::string & data) {return hash_sha256_hex(data.data(),data.size());}
common_tool_execution_result failure(const std::string & text) {
    return common_adapter_validation_failure("tool.skill.script.invalid",text,text);
}

}

bool common_try_register_skill_script_adapter(const common_tool_definition & definition,
        const common_native_tool_bindings & bindings, common_tool_registry & registry,
        bool & installed, std::string & error) {
    if(definition.name!="skill.script.run")return false;
    installed=false;
    if(!bindings.template_libraries || bindings.template_libraries->skill_bundles.empty() || !bindings.skill_sandbox ||
        bindings.skill_sandbox->script_profiles.empty() || bindings.skill_sandbox->backend=="none" ||
        !bindings.sandbox_execute || !bindings.resource_runtime.store)return true;
    installed=common_adapter_register_definition(definition,registry,[bindings](const std::string & input){
        const auto args=json::parse(input);std::string revision,error;
        const auto bundle=common_resolve_skill_bundle(bindings,args,revision,error);
        if(!bundle)return failure(error);
        const auto & config=*bindings.skill_sandbox;
        const auto profile_id=args.at("profile").get<std::string>();
        const auto found=config.script_profiles.find(profile_id);
        if(found==config.script_profiles.end())return failure("Interpreter profile is not configured. Use skill.files to inspect available profiles.");
        const auto & profile=found->second;
        const auto path=args.at("path").get<std::string>();
        const auto & files=bundle->at("files");
        const auto script=std::find_if(files.begin(),files.end(),[&](const json & f){return f.at("path")==path;});
        if(script==files.end())return failure("Script path is not a file in the pinned skill revision.");
        const auto arguments=args.value("arguments",std::vector<std::string>{});
        for(const auto & argument:arguments)if(argument.find('\0')!=std::string::npos)return failure("Script arguments cannot contain NUL.");
        const auto mode=common_agent_operation_review_policy(bindings.operation_reviews,"skill.script.run");
        if(mode==common_agent_operation_review_mode::deny)return failure("Host review policy denies skill script execution.");
        const auto state=bindings.operation_review_state;
        if(mode==common_agent_operation_review_mode::ask && (!state || !state->supports_host_review() || state->operation().empty()))
            return failure("Skill script review requires a resumable first-party host assignment.");
        const auto refs=args.value("resource_refs",std::vector<std::string>{});
        std::vector<agent_resource_descriptor> inputs;
        const auto authority=make_agent_resource_read_authority(bindings.resource_runtime,std::time(nullptr));
        size_t input_bytes=0;
        for(const auto & uri:refs) {
            agent_resource_descriptor descriptor;
            if(!bindings.resource_runtime.store->stat(uri,authority,descriptor,error))return failure(error);
            if(descriptor.size_bytes>16*1024*1024 || input_bytes>16*1024*1024-descriptor.size_bytes)
                return failure("Additional skill inputs exceed 16 MiB.");
            input_bytes+=descriptor.size_bytes;inputs.push_back(std::move(descriptor));
        }
        const auto invocation=json{{"skill_version",revision},{"script",path},{"script_sha256",script->at("sha256")},
            {"profile",profile_id},{"program",profile.program},{"interpreter_arguments",profile.arguments},
            {"arguments",arguments},{"resources",refs},{"execution_class",profile.execution_class}};
        const auto policy=config.classes.find(profile.execution_class);
        if(policy==config.classes.end())return failure("Script execution class is unavailable.");
        agent_resource_descriptor source;
        if(!common_prepare_skill_invocation_snapshot(bindings,*bundle,invocation,inputs,std::min(policy->second.limits.max_input_resource_bytes,size_t(32*1024*1024)),source,error))return failure(error);
        common_agent_sandbox_request request;
        const auto operation=mode==common_agent_operation_review_mode::ask ? state->operation() :
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+"-"+std::to_string(sequence.fetch_add(1));
        request.operation_id="skill-"+hash(json::array({bindings.tool_scope.namespace_id,bindings.tool_scope.project_id,bindings.tool_scope.session_id,
            bindings.tool_scope.turn_id,operation,invocation}).dump()).substr(0,32);
        request.logical_target="skill:"+revision+":"+path;
        request.result_schema="skill-script.v1";
        request.execution_class=profile.execution_class;request.limits=policy->second.limits;
        request.image=policy->second.image;
        if(request.image.empty() && config.backend=="docker")request.image=config.docker_default_image;
        request.network=common_agent_sandbox_network_scope::none;
        request.filesystem=policy->second.filesystem;
        request.artifacts.collect=policy->second.allow_artifacts;
        request.command.program=profile.program;request.command.arguments=profile.arguments;
        request.command.arguments.push_back("/workspace/source/"+path);
        request.command.arguments.insert(request.command.arguments.end(),arguments.begin(),arguments.end());
        request.command.working_directory="/workspace/source";
        request.source_snapshot_ref=source.uri;request.workspace.input_resources={source};
        request.review_mode=mode;request.review_context=invocation;
        request.review_prepared=[state,mode,can_dispatch=bindings.operation_dispatch_allowed,
                policy_id=bindings.operation_review_policy_id](const common_agent_prepared_operation & prepared){
            auto scoped=prepared;scoped.tool_name="skill.script.run";scoped.identity["profile_policy"]=policy_id;
            if(can_dispatch && !can_dispatch()) {
                common_agent_operation_review_result denied;denied.message="Assignment cancelled";return denied;
            }
            auto result=common_agent_review_operation(state,mode,scoped);
            if(result.status==common_agent_operation_review_status::permitted && can_dispatch) {
                const auto grant=result.dispatch;
                result.dispatch=[grant,can_dispatch]{return can_dispatch() && (!grant || grant());};
            }
            return result;
        };
        return bindings.sandbox_execute(std::move(request));
    },error,false,true);
    return true;
}
