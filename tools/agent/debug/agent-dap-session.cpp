#include "agent-dap-session.h"
#include "../code/agent-lsp-protocol.h"
#include "hash/hash.h"
#include "utf8-bounds.h"
#include <sheredom/subprocess.h>
#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <tuple>
#include <atomic>
#if defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace {
using json = nlohmann::ordered_json;
using clock_type = std::chrono::steady_clock;
struct session {
    subprocess_s process{};
    bool running = false;
    std::string scope, id, container, engine;
    clock_type::time_point deadline;
    int64_t seq = 0;
    int64_t stop_generation = 0;
    int64_t thread_hint = 0;
    bool stopped = false, terminated = false;
    json capabilities = json::object(), events = json::array(), stop = json::object();
    std::map<int64_t, json> responses;
    agent_lsp_message_decoder decoder{1024 * 1024};
    std::string stderr_tail;
    std::map<int64_t, bool> threads, frames, variables;
    std::string handle(const std::string & kind, int64_t value) const {
        const auto identity=id+":"+std::to_string(stop_generation)+":"+kind+":"+std::to_string(value);
        return kind+"-"+hash_sha256_hex(identity.data(),identity.size()).substr(0,24);
    }
    bool reference(const json & args, const std::string & kind, const std::map<int64_t,bool> & issued,
            int64_t & value, std::string & error) const {
        if (!args.contains("reference")) {
            if (issued.size()==1) { value=issued.begin()->first; return true; }
            error="Select one issued "+kind+" target; the reference is absent or ambiguous";return false;
        }
        if (args["reference"].is_number_integer()) { value=args["reference"].get<int64_t>();return true; }
        if (args["reference"].is_string()) for(const auto & candidate:issued) {
            if (handle(kind,candidate.first)==args["reference"].get<std::string>()) { value=candidate.first;return true; }
        }
        error="Target was not issued for this session, reference kind and stop generation";return false;
    }
    ~session() { close(); }
    void close() {
        if (!running) return;
        if(subprocess_alive(&process)) subprocess_terminate(&process);
        int code = 0; subprocess_join(&process, &code); subprocess_destroy(&process); running = false;
        // Killing a container client does not guarantee container termination.
        if (!container.empty()) {
            std::vector<std::string> values{engine, "rm", "-f", container}; std::vector<const char *> argv;
            for (const auto & value : values) argv.push_back(value.c_str()); argv.push_back(nullptr);
            subprocess_s cleanup{};
            if (subprocess_create(argv.data(), subprocess_option_search_user_path | subprocess_option_enable_async | subprocess_option_enable_async_no_wait |
                    subprocess_option_inherit_environment | subprocess_option_combined_stdout_stderr, &cleanup) == 0) {
                const auto end = clock_type::now() + std::chrono::seconds(3); char buffer[1024];
                while (subprocess_alive(&cleanup) && clock_type::now() < end) { subprocess_read_stdout(&cleanup, buffer, sizeof(buffer)); std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
                if (subprocess_alive(&cleanup)) subprocess_terminate(&cleanup);
                subprocess_join(&cleanup, &code); subprocess_destroy(&cleanup);
            }
        }
    }
    bool send(const json & value, std::string & error) {
        const auto bytes = agent_lsp_encode_message(value);
        if (!running || bytes.size()>65536) { error="DAP request exceeds its bound or adapter stopped";return false; }
#if defined(__linux__)
        const auto fd=fileno(subprocess_stdin(&process));
        const auto flags=fcntl(fd,F_GETFL);if(flags<0 || fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0) { error="Cannot bound DAP pipe writes";return false; }
        sigset_t blocked,previous;sigemptyset(&blocked);sigaddset(&blocked,SIGPIPE);
        pthread_sigmask(SIG_BLOCK,&blocked,&previous);
        const auto end=std::min(deadline,clock_type::now()+std::chrono::seconds(3));size_t sent=0;
        while(sent<bytes.size() && clock_type::now()<end) {
            const auto count=::write(fd,bytes.data()+sent,bytes.size()-sent);
            if(count>0) sent+=size_t(count);
            else if(count<0 && errno!=EAGAIN && errno!=EWOULDBLOCK && errno!=EINTR) break;
            else std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if(!sigismember(&previous,SIGPIPE)) { timespec zero{};sigtimedwait(&blocked,nullptr,&zero); }
        pthread_sigmask(SIG_SETMASK,&previous,nullptr);
        if(sent!=bytes.size()) { error="DAP pipe write failed or timed out";return false; }
        return true;
#else
        error="Interactive DAP transport is unavailable on this platform";return false;
#endif
    }
    int64_t request(const std::string & command, const json & args, std::string & error) {
        const auto number = ++seq;
        return send({{"seq", number}, {"type", "request"}, {"command", command}, {"arguments", args}}, error) ? number : 0;
    }
    bool pump(std::string & error) {
        char buffer[4096];
        for (size_t budget=0; budget<1024*1024; budget+=sizeof(buffer)) {
            const auto count = subprocess_read_stdout(&process, buffer, sizeof(buffer));
            if (!count) break;
            if (!decoder.feed(buffer, count, error)) return false;
            json value;
            while (decoder.pop(value)) {
                const auto type = value.value("type", "");
                if (type == "response") {
                    if (responses.size() >= 64) { error="DAP response budget exceeded"; return false; }
                    responses[value.value("request_seq", int64_t(0))] = value;
                } else if (type == "request") {
                    // No runInTerminal, attach or other reverse execution on the host.
                    if (!send({{"seq", ++seq}, {"type", "response"}, {"request_seq", value.value("seq", int64_t(0))},
                            {"command", value.value("command", "")}, {"success", false}, {"message", "Reverse requests are unsupported"}}, error)) return false;
                } else if (type == "event") {
                    const auto name=value.value("event", "");
                    if (name=="stopped") {
                        const auto body=value.value("body",json::object());
                        stop=json::object();
                        for(const auto * key:{"reason","description","text","threadId","allThreadsStopped"}) if(body.contains(key)) {
                            const auto & field=body[key];
                            if(field.is_string()) { const auto & text=field.get_ref<const std::string &>(); stop[key]=text.substr(0,common_utf8_prefix_bytes(text,512)); }
                            else if(field.is_primitive()) stop[key]=field;
                        }
                        thread_hint=body.value("threadId",int64_t(0)); stopped=true; ++stop_generation; threads.clear(); frames.clear(); variables.clear();
                    }
                    if (name=="continued") { stopped=false; stop=json::object(); threads.clear(); frames.clear(); variables.clear(); }
                    if (name=="terminated" || name=="exited") { terminated=true; stopped=false; stop=json::object(); }
                    if (name=="capabilities" && value.contains("body")) capabilities.update(value["body"].value("capabilities",json::object()));
                    if (value.dump().size()>16384) value={{"type","event"},{"event",name},{"truncated",true}};
                    while(!events.empty() && (events.size()>=16 || events.dump().size()+value.dump().size()>32768)) events.erase(events.begin());
                    events.push_back(std::move(value));
                }
            }
        }
        for (size_t budget=0; budget<65536; budget+=sizeof(buffer)) {
            const auto count=subprocess_read_stderr(&process,buffer,sizeof(buffer)); if(!count) break;
            stderr_tail.append(buffer,count); if(stderr_tail.size()>8192) stderr_tail.erase(0,stderr_tail.size()-8192);
        }
        if (clock_type::now() >= deadline) { error="Debug session lifetime expired"; return false; }
        return true;
    }
    bool wait(int64_t number, json & output, std::string & error, uint32_t timeout=30000) {
        const auto end=std::min(deadline,clock_type::now()+std::chrono::milliseconds(timeout));
        while(clock_type::now()<end) {
            if(!pump(error)) return false;
            const auto it=responses.find(number);
            if(it!=responses.end()) {
                output=it->second; responses.erase(it);
                if(!output.value("success",false)) { error=output.value("message","DAP request failed"); return false; }
                return true;
            }
            if(!subprocess_alive(&process)) { error="Debug adapter exited: "+stderr_tail; return false; }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        error="DAP request timed out"; return false;
    }
    bool call(const std::string & command, const json & args, json & output, std::string & error) {
        auto number=request(command,args,error); return number && wait(number,output,error);
    }
    json view() {
        return {{"session_id",id},{"state",terminated?"terminated":stopped?"stopped":"running"},
            {"stop_generation",stop_generation},{"stop",stop},{"capabilities",capabilities},{"events",events},
            {"limitations",json::array({"Variable rendering is adapter-defined and may invoke runtime inspection. No expression evaluation, assignment, attach or reverse execution is exposed."})}};
    }
};
}
struct agent_dap_service::impl {
    std::mutex mutex;
    std::map<std::string,std::unique_ptr<session>> sessions;
    std::atomic<bool> stopping{false};
    std::thread reaper;
    uint64_t next_id=0;
    impl() : reaper([this] {
        while(!stopping) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            std::lock_guard<std::mutex> lock(mutex);
            for(auto it=sessions.begin();it!=sessions.end();) {
                if(clock_type::now()>=it->second->deadline) it=sessions.erase(it); else ++it;
            }
        }
    }) {}
    ~impl() { stopping=true; reaper.join(); }
};
agent_dap_service::agent_dap_service():state(std::make_unique<impl>()) {}
agent_dap_service::~agent_dap_service()=default;
std::shared_ptr<agent_dap_service> agent_shared_dap_service() {
    static auto service=std::make_shared<agent_dap_service>(); return service;
}
bool agent_dap_service::start(const std::string & scope,const common_agent_docker_sandbox_config & config,
        const common_agent_sandbox_request & request,const json & launch,json & output,std::string & error) {
#if !defined(__linux__)
    error="Interactive DAP sandbox transport currently requires Linux";return false;
#endif
    std::lock_guard<std::mutex> lock(state->mutex);
    if(state->sessions.size()>=4) { error="Debug session capacity reached";return false; }
    std::vector<std::string> values;
    if(!common_agent_docker_command(config,request,values,error)) return false;
    auto entry=std::make_unique<session>();entry->scope=scope;
    const auto seed=scope+request.operation_id+std::to_string(++state->next_id);
    entry->id="debug-"+hash_sha256_hex(seed.data(),seed.size()).substr(0,24);
    entry->engine=values.front();entry->container="llama-agent-"+entry->id;
    entry->deadline=clock_type::now()+std::chrono::milliseconds(std::min(request.limits.timeout_ms,uint32_t(600000)));
    values.insert(values.begin()+2,{"--interactive","--name",entry->container});
    std::vector<const char *> argv;for(const auto & v:values) argv.push_back(v.c_str());argv.push_back(nullptr);
    if(subprocess_create(argv.data(),subprocess_option_search_user_path|subprocess_option_enable_async|subprocess_option_enable_async_no_wait|subprocess_option_inherit_environment,&entry->process)) { error="Cannot launch DAP sandbox";return false; }
    entry->running=true;
    json response;
    const auto initialize=entry->request("initialize",{{"clientID","llama-agent"},{"adapterID","host-configured"},{"linesStartAt1",true},{"columnsStartAt1",true},
            {"pathFormat","path"},{"supportsRunInTerminalRequest",false},{"supportsVariablePaging",true}},error);
    if(!initialize || !entry->wait(initialize,response,error,120000)) return false;
    entry->capabilities=response.value("body",json::object());
    if(!entry->capabilities.is_object() || entry->capabilities.dump().size()>8192) { error="DAP capabilities exceed their bound";return false; }
    auto launch_arguments=launch;launch_arguments.erase("initialBreakpoints");
    const auto number=entry->request("launch",launch_arguments,error);if(!number) return false;
    // launch may respond only after configurationDone; do not wait on it first.
    const auto initialized_end=std::min(entry->deadline,clock_type::now()+std::chrono::seconds(30));bool initialized=false;
    while(clock_type::now()<initialized_end && !initialized) {
        if(!entry->pump(error)) return false;
        for(const auto & event:entry->events) if(event.value("event","")=="initialized") initialized=true;
        if(!initialized) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if(!initialized) { error="DAP initialized event not received";return false; }
    if(launch.contains("initialBreakpoints")) for(const auto & bp:launch["initialBreakpoints"])
        if(!entry->call("setBreakpoints",bp,response,error)) return false;
    if(entry->capabilities.value("supportsConfigurationDoneRequest",false) && !entry->call("configurationDone",json::object(),response,error)) return false;
    if(!entry->wait(number,response,error)) return false;
    output=entry->view(); output["source_snapshot"]={{"resource_uri",request.workspace.source_snapshot_uri},{"manifest_sha256",request.workspace.source_snapshot_sha256}};
    state->sessions[entry->id]=std::move(entry);return true;
}
bool agent_dap_service::command(const std::string & scope,const std::string & method,const json & args,json & output,std::string & error) {
    std::lock_guard<std::mutex> lock(state->mutex);
    const auto it=state->sessions.find(args.at("session_id").get<std::string>());
    if(it==state->sessions.end() || it->second->scope!=scope) { error="Debug session unavailable in this scope";return false; }
    auto & entry=*it->second;
    if(method=="debug.control" && args.value("action","")=="terminate") {
        json ignored;entry.call("disconnect",{{"terminateDebuggee",true}},ignored,error);
        output={{"session_id",entry.id},{"state","closed"}};state->sessions.erase(it);error.clear();return true;
    }
    if(!entry.pump(error)) { state->sessions.erase(it);return false; }
    const auto generation=args.value("stop_generation",int64_t(-1));
    const auto action=method=="debug.breakpoints"?"set":args.value("action","status");
    if(action=="status") { output=entry.view();entry.events=json::array();return true; }
    if(method=="debug.control" && action=="pause") {
        if(entry.terminated) { error="Program has terminated";return false; }
        if(!entry.stopped) {
            json response;
            if(!entry.thread_hint) {
                if(!entry.call("threads",json::object(),response,error)) return false;
                const auto threads=response.value("body",json::object()).value("threads",json::array());
                if(threads.empty()) { error="No running thread is available to pause";return false; }
                entry.thread_hint=threads.at(0).at("id").get<int64_t>();
            }
            if(!entry.call("pause",{{"threadId",entry.thread_hint}},response,error)) return false;
        }
        output=entry.view();return true;
    }
    if(!entry.stopped || generation!=entry.stop_generation) { error="Operation requires the current stopped generation";return false; }
    json response;
    if(method=="debug.breakpoints") {
        const auto path=args.at("path").get<std::string>();
        if(!entry.call("setBreakpoints",{{"source",{{"path","/workspace/writable/lifecycle/source/"+path}}},{"breakpoints",args.at("breakpoints")}},response,error)) return false;
    } else if(method=="debug.inspect") {
        int64_t id=0;
        if(action!="threads") {
            const auto kind=action=="stack"?"thread":action=="scopes"?"frame":"variables";
            const auto & issued=action=="stack"?entry.threads:action=="scopes"?entry.frames:entry.variables;
            if(!entry.reference(args,kind,issued,id,error)) return false;
        }
        if(action=="threads") {
            if(!entry.call("threads",json::object(),response,error)) return false;
            for(const auto & t:response.value("body",json::object()).value("threads",json::array())) entry.threads[t.at("id").get<int64_t>()]=true;
        } else if(action=="stack") {
            if(!entry.threads.count(id)) { error="Thread reference was not issued in this stop";return false; }
            if(!entry.call("stackTrace",{{"threadId",id},{"startFrame",0},{"levels",16}},response,error)) return false;
            for(const auto & f:response.value("body",json::object()).value("stackFrames",json::array())) entry.frames[f.at("id").get<int64_t>()]=true;
        } else if(action=="scopes") {
            if(!entry.frames.count(id)) { error="Frame reference was not issued in this stop";return false; }
            if(!entry.call("scopes",{{"frameId",id}},response,error)) return false;
            for(const auto & s:response.value("body",json::object()).value("scopes",json::array())) entry.variables[s.at("variablesReference").get<int64_t>()]=true;
        } else if(action=="variables") {
            if(!id || !entry.variables.count(id)) { error="Variable reference was not issued in this stop";return false; }
            if(!entry.call("variables",{{"variablesReference",id},{"start",0},{"count",32}},response,error)) return false;
            for(const auto & v:response.value("body",json::object()).value("variables",json::array())) if(v.value("variablesReference",int64_t(0))) entry.variables[v.at("variablesReference").get<int64_t>()]=true;
        } else { error="Unsupported debug inspection";return false; }
    } else if(method=="debug.control") {
        int64_t id=0;
        if(!entry.reference(args,"thread",entry.threads,id,error)) return false;
        if(!entry.threads.count(id)) { error="Thread reference was not issued in this stop";return false; }
        const std::map<std::string,std::string> actions={{"continue","continue"},{"next","next"},{"step_in","stepIn"},{"step_out","stepOut"}};
        const auto found=actions.find(action);if(found==actions.end()) { error="Unsupported debug control";return false; }
        const auto before=entry.stop_generation;
        if(!entry.call(found->second,{{"threadId",id}},response,error)) return false;
        if(entry.stop_generation==before) { entry.stopped=false;entry.stop=json::object();entry.threads.clear();entry.frames.clear();entry.variables.clear(); }
    } else { error="Unsupported debug operation";return false; }
    auto body=response.value("body",json::object());
    for (const auto & spec : {std::make_tuple("threads","id","thread"),std::make_tuple("stackFrames","id","frame"),
            std::make_tuple("scopes","variablesReference","variables"),std::make_tuple("variables","variablesReference","variables")}) {
        const auto field=std::get<0>(spec);
        if(body.contains(field) && body[field].is_array()) for(auto & item:body[field]) {
            const auto value=item.value(std::get<1>(spec),int64_t(0));
            if(value) item["target"]=entry.handle(std::get<2>(spec),value);
        }
    }
    output=entry.view();output["response"]=std::move(body);entry.events=json::array();
    if(output.dump().size()>60000) { output.erase("response");output["result_truncated"]=true; }
    return true;
}
