#include "agent/tooling/adapters/families/skill-adapters.h"
#include "agent/template-library.h"
#include "agent/sandbox/sandbox-host-config.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "base64.hpp"
#include "hash/hash.h"
#include "plan/plan-in-memory.h"
#include <stdexcept>
#include <ctime>

using json=nlohmann::ordered_json;
static void check(bool ok,const std::string & error) {if(!ok)throw std::runtime_error(error);}
int main() {
    auto libraries=std::make_shared<common_agent_template_library_snapshot>();
    common_agent_template_library_manifest manifest;manifest.library_id="skills";manifest.level="project";
    manifest.namespace_id="local";manifest.project_id="project";manifest.fingerprint=std::string(64,'a');
    manifest.definition_prefix="library:skills:"+manifest.fingerprint+":";
    const auto revision=manifest.definition_prefix+"blueprint:fixture";manifest.blueprints["fixture"]=revision;
    libraries->revisions.push_back(manifest);
    const std::string code="print('skill fixture')\n";
    libraries->skill_bundles[revision]=json{{"id","fixture"},{"metadata",json::object()},{"files",json::array({{
        {"path","scripts/run.py"},{"sha256",hash_sha256_hex(code.data(),code.size())},{"content_base64",base64::encode(code)}}})}}.get<common_agent_skill_bundle>();
    auto sandbox=std::make_shared<common_agent_sandbox_host_config>();sandbox->backend="docker";
    sandbox->docker_default_image="fixture-image";
    sandbox->script_profiles["python"]={"python3",{},"skill-script"};
    sandbox->classes["skill-script"].execution_class="skill-script";
    sandbox->classes["skill-script"].limits.max_input_resource_bytes=32*1024*1024;
    agent_catalogued_resource_store resources(std::make_shared<agent_in_memory_blob_store>(),std::make_unique<agent_in_memory_resource_catalog>());
    common_native_tool_bindings bindings;bindings.template_libraries=libraries;bindings.skill_sandbox=sandbox;
    bindings.tool_scope.namespace_id="local";bindings.tool_scope.project_id="project";bindings.tool_scope.session_id="session";
    bindings.tool_scope.turn_id="turn";bindings.resource_runtime.store=&resources;
    bindings.resource_runtime.namespace_id="local";bindings.resource_runtime.project_id="project";
    bindings.resource_runtime.session_id="session";bindings.resource_runtime.turn_id="turn";
    int calls=0;common_agent_sandbox_request captured;
    bindings.sandbox_execute=[&](common_agent_sandbox_request request) {++calls;captured=std::move(request);
        return common_tool_execution_result::success("{\"status\":\"completed\"}");};
    common_tool_catalog catalog;common_tool_bootstrap_result bootstrap;std::string error;
    check(catalog.bootstrap("all-configured",bootstrap,error),error);
    const auto make=[&](common_native_tool_bindings b) {
        common_tool_registry registry;bool installed=false;std::string error;
        for(const auto * name:{"skill.files","skill.file.open","skill.script.run"}) {
            const auto * def=catalog.find_definition(name);check(def!=nullptr,"missing skill tool definition");
            if(std::string(name)=="skill.script.run")check(common_try_register_skill_script_adapter(*def,b,registry,installed,error),error);
            else check(common_try_register_skill_tool_adapter(*def,b,registry,installed,error),error);
            check(installed,error);
        }
        return registry;
    };
    auto registry=make(bindings);
    auto result=registry.execute({"skill.files",json{{"skill_version",revision}}.dump()});check(result.ok,result.safe_summary);
    check(json::parse(result.output)["files"][0]["path"]=="scripts/run.py","wrong file list");
    result=registry.execute({"skill.file.open",json{{"skill_version",revision},{"path","scripts/run.py"}}.dump()});check(result.ok,result.safe_summary);
    const auto uri=json::parse(result.output)["resource_ref"].get<std::string>();std::string bytes;
    const auto authority=make_agent_resource_read_authority(bindings.resource_runtime,std::time(nullptr));
    check(resources.read_bytes(uri,authority,1024,bytes,error) && bytes==code,"file bytes changed");
    check(!registry.execute({"skill.file.open",json{{"skill_version",revision},{"path","../run.py"}}.dump()}).ok,"path escape accepted");
    const auto invocation=json{{"skill_version",revision},{"path","scripts/run.py"},{"profile","python"},{"arguments",json::array({"literal; echo value"})}}.dump();
    result=registry.execute({"skill.script.run",invocation});check(result.ok,result.safe_summary);
    check(calls==1 && captured.command.program=="python3" && captured.command.arguments.back()=="literal; echo value","script argument vector changed");
    check(captured.command.arguments[0]=="/workspace/source/scripts/run.py" && !captured.source_snapshot_ref.empty(),"source snapshot not bound");
    const auto snapshot=captured.source_snapshot_ref;
    check(registry.execute({"skill.script.run",invocation}).ok && captured.source_snapshot_ref==snapshot,"review retry changed invocation snapshot");
    auto denied=bindings;denied.operation_reviews["skill.script.run"]="deny";
    auto denied_registry=make(denied);check(!denied_registry.execute({"skill.script.run",invocation}).ok && calls==2,"denied script executed");
    auto outside=bindings;outside.tool_scope.project_id="other";auto outside_registry=make(outside);
    check(!outside_registry.execute({"skill.files",json{{"skill_version",revision}}.dump()}).ok,"skill crossed project scope");
    check(!outside_registry.execute({"skill.script.run",invocation}).ok && calls==2,"script crossed project scope");
    auto asking=bindings;asking.operation_reviews["skill.script.run"]="ask";
    auto asking_registry=make(asking);
    check(!asking_registry.execute({"skill.script.run",invocation}).ok && calls==2,"unresumable review executed");
    const auto invalid_input=json{{"skill_version",revision},{"path","scripts/run.py"},{"profile","python"},
        {"resource_refs",json::array({"agent-resource://resource/not-issued"})}}.dump();
    check(!registry.execute({"skill.script.run",invalid_input}).ok && calls==2,"unissued input executed");
    common_plan_in_memory_store plans;check(plans.open("",error),error);
    common_plan_state plan;plan.id="task";plan.goal="Run pinned skill";
    plan.namespace_id="local";plan.project_id="project";plan.session_id="session";plan.turn_id="turn";
    plan.derived_from_plan_id=revision;check(plans.create(plan,error),error);
    const std::string plan_id="task";auto pinned=bindings;pinned.plan_store=&plans;pinned.plan_id=&plan_id;
    auto pinned_registry=make(pinned);
    check(pinned_registry.execute({"skill.files","{}"}).ok,"active method did not supply pinned revision");
    check(!pinned_registry.execute({"skill.files",json{{"skill_version","other-revision"}}.dump()}).ok,
        "active method accepted a different revision");
    libraries->excluded_skills["skills"].insert("fixture");
    check(!pinned_registry.execute({"skill.files","{}"}).ok,"excluded pinned method still reads files");
    check(!registry.execute({"skill.script.run",invocation}).ok && calls==2,"excluded historical method executed");
    return 0;
}
