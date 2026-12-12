#include "tools/agent/debug/agent-dap-session.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>

using json=nlohmann::ordered_json;
int main(int argc,char ** argv) {
    assert(argc>=2);
    const bool real=std::string(argv[1])=="--real";
    assert(!real || argc==8 || argc==9);
    auto root=std::filesystem::temp_directory_path()/("agent-dap-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root/"source");std::filesystem::create_directories(root/"writable");std::filesystem::create_directories(root/"artifacts");
    common_agent_sandbox_request request;request.operation_id="dap-contract";request.command.program="fixture";
    request.image=real?argv[7]:"fixture";request.workspace={real?argv[2]:(root/"source").string(),(root/"writable").string(),(root/"artifacts").string(),"resource://snapshot","sha256:test",{}};
    request.filesystem=common_agent_sandbox_filesystem_scope::workspace_write;request.limits.timeout_ms=120000;request.limits.memory_bytes=2ULL*1024*1024*1024;request.limits.process_count=256;request.limits.cpu_count=2;
    const std::string source=real?argv[5]:"main.cpp";
    const std::string program=real?argv[4]:"build/app";
    if(real) request.command={"python3",{"/opt/llama-agent/agent-debug-launch.py","--system",argv[3],"--unit",std::string(argv[3])=="cmake"?"CMakeLists.txt":std::string(argv[3])=="cargo"?"Cargo.toml":"App.csproj","--program",program,"--adapter",std::string(argv[3])=="dotnet"?"/opt/llama-agent/debug/netcoredbg/netcoredbg":"/usr/bin/lldb-dap-18"},"/workspace/source"};
    if(real && std::string(argv[3])=="dotnet") request.command.arguments.push_back("--adapter-arg=--interpreter=vscode");
    if(real) { request.command.arguments.insert(request.command.arguments.begin(), {"--signal=TERM","--kill-after=2s","120s","python3"});request.command.program="timeout"; }
    agent_dap_service service;std::string error;json output;
    const auto bp=json{{"source",{{"path","/workspace/writable/lifecycle/source/"+source}}},{"breakpoints",json::array({{{"line",real?std::stoi(argv[6]):4}}})}};
    json launch={{"program","/workspace/writable/lifecycle/"+program},{"cwd","/workspace/writable/lifecycle/source"},{"stopOnEntry",true},{"stopAtEntry",true},{"disableASLR",false},{"initialBreakpoints",json::array({bp})}};
    if(real && std::string(argv[3])!="dotnet") launch["initCommands"]=json::array({"settings set target.disable-aslr false"});
    if(!service.start("scope-a",{real?(argc==9?argv[8]:"podman"):argv[1],""},request,launch,output,error)) { std::cerr<<error<<'\n';return 1; }
    const auto id=output.at("session_id");
    auto command=[&](const std::string & tool,json args) {
        args["session_id"]=id;
        if(!service.command("scope-a",tool,args,output,error)) { std::cerr<<tool<<": "<<error<<'\n';std::abort(); }
    };
    auto stop=[&] {
        for(int i=0;i<1500;++i) {
            command("debug.inspect",{{"action","status"}});
            if(output["state"]=="stopped") return;
            if(output["state"]=="terminated") { std::cerr<<output.dump()<<'\n';std::abort(); }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::abort();
    };
    stop();
    const auto retained_stop=output.at("stop");
    assert(!retained_stop.empty() && retained_stop.contains("reason"));
    command("debug.inspect",{{"action","status"}});
    assert(output.at("stop")==retained_stop); // Draining events must not discard the current stop reason.
    assert(!service.command("scope-b","debug.inspect",{{"session_id",id}},output,error));
    stop();
    auto threads=[&] {
        const auto generation=output.at("stop_generation");
        command("debug.inspect",{{"action","threads"},{"stop_generation",generation}});
        return output.at("response").at("threads").at(0).at("id");
    };
    auto thread=threads();
    const auto thread_target=output.at("response").at("threads").at(0).at("target");
    command("debug.inspect",{{"action","stack"},{"reference",thread_target},{"stop_generation",output["stop_generation"]}});
    if(!real) command("debug.inspect",{{"action","stack"},{"stop_generation",output["stop_generation"]}});
    if(real) { command("debug.control",{{"action","continue"},{"reference",thread},{"stop_generation",output["stop_generation"]}});stop();thread=threads(); }
    const auto generation=output.at("stop_generation");
    command("debug.inspect",{{"action","stack"},{"reference",thread},{"stop_generation",generation}});
    const auto frame=output.at("response").at("stackFrames").at(0).at("id");
    const auto frame_target=output.at("response").at("stackFrames").at(0).at("target");
    assert(!service.command("scope-a","debug.inspect",{{"session_id",id},{"action","scopes"},{"reference",thread_target},{"stop_generation",generation}},output,error));
    command("debug.inspect",{{"action","scopes"},{"reference",frame_target},{"stop_generation",generation}});
    const auto scopes=output.at("response").at("scopes");json locals=nullptr;
    for(const auto & scope:scopes) {
        if(scope.value("expensive",false) || scope.value("variablesReference",int64_t(0))==0) continue;
        command("debug.inspect",{{"action","variables"},{"reference",scope["target"]},{"stop_generation",generation}});
        for(const auto & value:output.at("response").value("variables",json::array())) if(value.value("name","")=="left") locals=value;
    }
    if(locals.is_null() || locals.value("value","")!="2") { std::cerr<<output.dump()<<" locals="<<locals.dump()<<'\n';std::abort(); }
    command("debug.breakpoints",{{"path",source},{"breakpoints",bp["breakpoints"]},{"stop_generation",generation}});
    assert(output.at("response").at("breakpoints").at(0).value("verified",false));
    command("debug.control",{{"action","next"},{"reference",thread},{"stop_generation",generation}});stop();
    assert(!service.command("scope-a","debug.inspect",{{"session_id",id},{"action","scopes"},{"reference",frame},{"stop_generation",generation}},output,error));
    assert(!service.command("scope-a","debug.inspect",{{"session_id",id},{"action","scopes"},{"reference",frame_target},{"stop_generation",output["stop_generation"]}},output,error));
    command("debug.control",{{"action","terminate"}});
    assert(output["state"]=="closed");
    assert(!service.command("scope-a","debug.inspect",{{"session_id",id}},output,error));
    if(!real) {
        request.command.program="quiet";request.limits.timeout_ms=100;
        common_agent_sandbox_docker_runtime batch({argv[1],""});common_agent_sandbox_result result;
        assert(batch.execute(request,result,error) && result.status==common_agent_sandbox_status::timed_out);
        request.limits.timeout_ms=120000;
        for(const auto * failure:{"closed","malformed"}) {
            request.command.program=failure;
            assert(!service.start("scope-a",{argv[1],""},request,launch,output,error));
            assert(!error.empty());
        }
    }
    if(real) {
        std::ifstream file(root/"writable/lifecycle/result.json");json preparation;file>>preparation;
        assert(preparation["execution_mode"]=="build_for_debug" && preparation["stages"].size()==2);
    }
    std::filesystem::remove_all(root);std::cout<<"DAP launch, breakpoint, locals, step, stale/scope rejection and cleanup passed\n";
}
