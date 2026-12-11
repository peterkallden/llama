#include "agent-debug-runtime.h"
#include <filesystem>
#include <algorithm>

namespace {
using json=nlohmann::ordered_json;
class runtime final:public common_agent_sandbox_runtime {
public:
    common_agent_docker_sandbox_config config;
    std::string scope;
    json launch;
    common_agent_sandbox_capabilities capabilities() const override { return common_agent_sandbox_docker_runtime{}.capabilities(); }
    bool execute(const common_agent_sandbox_request & request,common_agent_sandbox_result & result,std::string & error) override {
        json output;
        if(!agent_shared_dap_service()->start(scope,config,request,launch,output,error)) {
            result.status=common_agent_sandbox_status::failed;result.error=error;return false;
        }
        result.status=common_agent_sandbox_status::completed;result.exit_code=0;
        result.stdout_excerpt=output.dump();result.backend_execution_id="dap/"+output.at("session_id").get<std::string>();return true;
    }
};
}
std::shared_ptr<common_agent_sandbox_runtime> agent_make_debug_runtime(const common_agent_sandbox_host_config & config,
        const std::string & scope,common_agent_sandbox_request & request,std::string & error) {
    if(config.backend!="docker") { error="Persistent DAP currently requires a Docker-compatible sandbox";return {}; }
    const auto spec=json::parse(request.command.arguments.at(0));
    const auto profile=config.development_targets.find(request.logical_target);
    const auto adapter=config.debug_adapters.find(spec.at("adapter").get<std::string>());
    if(profile==config.development_targets.end() || adapter==config.debug_adapters.end()) { error="Lifecycle target or debug adapter unavailable";return {}; }
    const auto system=common_agent_development_adapter_system(profile->second);
    if(system.empty()) { error="Debug reproduction requires a lifecycle target";return {}; }
    auto result=std::make_shared<runtime>();result->config={config.docker_executable,config.docker_default_image};result->scope=scope;
    const auto program=spec.at("program").get<std::string>();
    result->launch=adapter->second.launch_options;
    result->launch.update(json{{"program","/workspace/writable/lifecycle/"+program},{"args",spec.value("arguments",json::array())},
        {"cwd","/workspace/writable/lifecycle/source"},{"stopOnEntry",true},{"stopAtEntry",true},{"disableASLR",false},{"console","internalConsole"}});
    result->launch["initialBreakpoints"]=json::array();
    for(const auto & bp:spec.value("breakpoints",json::array())) result->launch["initialBreakpoints"].push_back({
        {"source",{{"path","/workspace/writable/lifecycle/source/"+bp.at("path").get<std::string>()}}},{"breakpoints",bp.at("breakpoints")}});
    request.command.program="python3";
    request.command.arguments={"/opt/llama-agent/agent-debug-launch.py","--system",system,"--unit",spec.at("unit").get<std::string>(),
        "--configuration",spec.value("configuration","Debug"),"--program",program,"--adapter",adapter->second.program};
    if(spec.contains("preset")) { request.command.arguments.push_back("--preset");request.command.arguments.push_back(spec.at("preset")); }
    for(const auto & argument:adapter->second.arguments) request.command.arguments.push_back("--adapter-arg="+argument);
    // Container-side deadline also applies if the daemon/client disappears.
    request.command.arguments.insert(request.command.arguments.begin(), {"--signal=TERM", "--kill-after=2s",
        std::to_string(std::max(uint32_t(1),std::min(request.limits.timeout_ms,uint32_t(600000))/1000))+"s", "python3"});
    request.command.program="timeout";
    request.review_context["debug_launch"]=result->launch;
    request.command.working_directory="/workspace/source";
    request.result_schema="debug-session.v1";
    return result;
}
