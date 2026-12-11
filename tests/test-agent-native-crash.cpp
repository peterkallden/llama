#include "agent-native-crash.h"
#include "agent-crash-evidence.h"
#include "agent/tooling/contracts/project-source-contract.h"
#ifdef LLAMA_NATIVE_CRASH_RESOURCE_TESTS
#include "tools/agent/resource/agent-resource-store.h"
#endif
#include <fstream>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>

int main() {
    common_project_source_request selection; std::string selection_error;
    assert(common_project_source_request_from_json("diagnostics.native_crash", {{"receipt_ref","resource://receipt"}}, selection, selection_error));
    assert(!selection.required);
    assert(common_project_source_request_from_json("diagnostics.native_crash", {{"executable","app"},{"dump","core"}}, selection, selection_error));
    assert(selection.required);
    const auto gdb = agent_gdb_mi_argv("build/llama-agent", "artifacts/core.123");
    assert(gdb.size() == 17);
    assert(gdb[0] == "gdb");
    assert(gdb[6] == "set auto-load off");
    assert(gdb[8] == "set pagination off");
    assert(gdb[12] == "interpreter-exec mi \"-stack-list-frames\"");
    assert(gdb[15] == "build/llama-agent");
    assert(gdb[16] == "artifacts/core.123");

    const auto cdb = agent_cdb_argv("llama-agent.exe", "artifacts/crash.dmp");
    assert(cdb.size() == 6);
    assert(cdb[0] == "cdb.exe");
    assert(cdb[2] == "artifacts/crash.dmp");
    assert(cdb[3] == "-c");
    assert(cdb[4] == "!analyze -v; kv; q");
    assert(cdb[5] == "llama-agent.exe");

    const auto gdb_result = agent_parse_gdb_mi(
        R"(^done,signal-name="SIGSEGV",signal-meaning="Segmentation fault",stack=[frame={level="0",addr="0x1234",func="crash_here",file="crash.cpp",line="42"},frame={level="1",addr="0x5678",func="main",file="main.cpp",line="17"}])");
    assert(gdb_result.status == agent_native_crash_status::analyzed);
    assert(gdb_result.signal_or_exception == "SIGSEGV");
    assert(gdb_result.faulting_function == "crash_here");
    assert(gdb_result.symbol_quality == "full");
    assert(gdb_result.stack.size() == 2);

    const auto wrapped = agent_parse_gdb_mi("~" + nlohmann::json(
        R"(^done,stack=[frame={level="0",addr="0x1234",func="main",file="main.c",line="1"}])").dump() + "\n" +
        "~" + nlohmann::json(R"(^done,threads=[{frame={level="0",addr="0x1234",func="main"}}])").dump());
    assert(wrapped.stack.size() == 1 && wrapped.stack[0].function == "main" && wrapped.symbol_quality == "full");
    const auto cdb_result = agent_parse_cdb_output(
        "ExceptionCode:    c0000005 (Access violation)\n"
        "MODULE_NAME: llama_agent\n"
        "FAULTING_IP:\n"
        "llama_agent!crash_here+0x23\n"
        "FAILURE_BUCKET_ID: NULL_POINTER_READ_c0000005\n"
        "STACK_TEXT:\n"
        "00000000 00000000 00000000 llama_agent!crash_here+0x23\n"
        "00000000 00000000 00000000 llama_agent!main+0x10\n");
    assert(cdb_result.status == agent_native_crash_status::analyzed);
    assert(cdb_result.signal_or_exception == "c0000005 (Access violation)");
    assert(cdb_result.faulting_module == "llama_agent");
    assert(cdb_result.faulting_function == "crash_here+0x23");
    assert(cdb_result.fault_address == "llama_agent!crash_here+0x23");
    assert(cdb_result.failure_bucket == "NULL_POINTER_READ_c0000005");
    assert(cdb_result.stack.size() == 2);

    const auto malformed = agent_parse_gdb_mi("^done,thread-id=\"1\"");
    assert(malformed.status == agent_native_crash_status::parse_failed);
#ifdef LLAMA_NATIVE_CRASH_RESOURCE_TESTS
    {
        using json=nlohmann::ordered_json;
        auto blobs=std::make_shared<agent_in_memory_blob_store>();
        agent_catalogued_resource_store store(blobs,std::make_unique<agent_in_memory_resource_catalog>());
        agent_resource_runtime runtime;runtime.store=&store;runtime.project_id="project-a";
        auto put=[&](const std::string & name,const std::string & bytes,const std::string & purpose) {
            agent_resource_put_request request;request.name=name;request.bytes=bytes;request.bytes_are_authoritative=true;
            request.scope=common_runtime_resource_scope::project;request.project_id="project-a";
            request.metadata.purpose=purpose;request.lineage.derivation=purpose=="development_execution_receipt"?
                "development-execution-receipt:v1":"development-execution-artifact:v1";
            agent_resource_descriptor descriptor;std::string error;assert(store.put_bytes(request,descriptor,error));return descriptor;
        };
        auto executable=put("crash/program",std::string("ELF\0binary",10),"development_execution_artifact");
        auto core=put("crash/core",std::string("core\0bytes",10),"development_execution_artifact");
        auto item=[](const auto & file) {return json{{"name",file.name},{"sha256","sha256:"+file.sha256}};};
        json bundle={{"schema","native-crash-bundle.v1"},{"executable",item(executable)},{"dump",item(core)}};
        auto manifest=put("one.crash.json",bundle.dump(),"development_execution_artifact");
        auto artifact=[&](const auto & file,const std::string & mime="application/octet-stream") {
            auto value=item(file);value["uri"]=file.uri;value["size_bytes"]=file.size_bytes;value["mime_type"]=mime;return value;
        };
        json receipt={{"schema","development-execution-receipt.v1"},{"source_snapshot",{{"resource_uri","source"},{"manifest_sha256","sha256:"+std::string(64,'0')}}},
            {"artifacts",json::array({artifact(executable),artifact(core),artifact(manifest,"application/vnd.llama-agent.native-crash-bundle+json")})}};
        auto retained=put("receipt",receipt.dump(),"development_execution_receipt");
        std::filesystem::path temporary;
        {
            agent_crash_evidence evidence;evidence.load(json{{"receipt_ref",retained.uri}},runtime);temporary=evidence.root;
            std::ifstream file(temporary/evidence.executable,std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(file)),{});assert(bytes==std::string("ELF\0binary",10));
            assert(evidence.provenance["receipt_ref"]==retained.uri);
        }
        assert(!std::filesystem::exists(temporary));
        runtime.project_id="project-b";
        bool denied=false;try {agent_crash_evidence evidence;evidence.load(json{{"receipt_ref",retained.uri}},runtime);}catch(const std::exception &){denied=true;}
        assert(denied);runtime.project_id="project-a";
        receipt["artifacts"][0]["sha256"]="sha256:wrong";
        retained=put("tampered",receipt.dump(),"development_execution_receipt");
        denied=false;try {agent_crash_evidence evidence;evidence.load(json{{"receipt_ref",retained.uri}},runtime);}catch(const std::exception &){denied=true;}
        assert(denied);
        const auto failed=agent_execute_native_crash(json{{"receipt_ref",retained.uri}}.dump(),"none","","","",{},&runtime);
        assert(!failed.ok && failed.failure_code=="tool.diagnostics.native_crash.invalid_receipt");
    }
#endif
    return 0;
}
