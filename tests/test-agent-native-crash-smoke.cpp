#include "agent-native-crash.h"
#ifdef LLAMA_NATIVE_CRASH_RESOURCE_TESTS
#include "tools/agent/resource/agent-resource-store.h"
#endif
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#ifdef NDEBUG
#undef NDEBUG
#endif

#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <string>

int main() {
#ifndef LLAMA_NATIVE_CRASH_RESOURCE_TESTS
    if (std::getenv("LLAMA_AGENT_NATIVE_CRASH_REQUIRE_RECEIPT")) {
        std::fputs("Receipt resource tests were not built.\n",stderr);return 1;
    }
#endif
    const char * root = std::getenv("LLAMA_AGENT_NATIVE_CRASH_SMOKE_ROOT");
    const char * executable = std::getenv("LLAMA_AGENT_NATIVE_CRASH_SMOKE_EXECUTABLE");
    const char * dump = std::getenv("LLAMA_AGENT_NATIVE_CRASH_SMOKE_DUMP");
    if (root == nullptr || executable == nullptr || dump == nullptr ||
            std::string(root).empty() || std::string(executable).empty() || std::string(dump).empty()) return 77;

    const auto result = agent_execute_native_crash(
        std::string("{\"executable\":\"") + executable + "\",\"dump\":\"" + dump + "\"}",
        "auto", "gdb", "cdb.exe", root);
    if (!result.ok) {
        std::fprintf(stderr, "native crash smoke failed: %s\n%s\n",
                result.failure_code.c_str(), result.raw_diagnostic.c_str());
    }
    assert(result.ok);
    assert(result.output.find("native_crash") != std::string::npos);
    assert(result.output.find("analyzed") != std::string::npos);
#ifdef LLAMA_NATIVE_CRASH_RESOURCE_TESTS
    using json=nlohmann::ordered_json;
    auto blobs=std::make_shared<agent_in_memory_blob_store>();
    agent_catalogued_resource_store store(blobs,std::make_unique<agent_in_memory_resource_catalog>());
    agent_resource_runtime runtime;runtime.store=&store;runtime.project_id="crash-smoke";
    json artifacts=json::array();bool has_bundle=false;std::string error;
    for(const auto & entry:std::filesystem::recursive_directory_iterator(root)) {
        if(!entry.is_regular_file() || entry.is_symlink()) continue;
        const auto name=std::filesystem::relative(entry.path(),root).generic_string();
        std::ifstream file(entry.path(),std::ios::binary);
        agent_resource_put_request put;put.name=name;put.bytes.assign(std::istreambuf_iterator<char>(file),{});
        put.bytes_are_authoritative=true;put.scope=common_runtime_resource_scope::project;put.project_id=runtime.project_id;
        put.metadata.purpose="development_execution_artifact";put.lineage.derivation="development-execution-artifact:v1";
        agent_resource_descriptor descriptor;assert(store.put_bytes(put,descriptor,error));
        const bool manifest=name.size()>=11 && name.substr(name.size()-11)==".crash.json";has_bundle|=manifest;
        artifacts.push_back({{"uri",descriptor.uri},{"name",name},{"sha256","sha256:"+descriptor.sha256},
            {"size_bytes",descriptor.size_bytes},{"mime_type",manifest?"application/vnd.llama-agent.native-crash-bundle+json":"application/octet-stream"}});
    }
    if(std::getenv("LLAMA_AGENT_NATIVE_CRASH_REQUIRE_RECEIPT")) assert(has_bundle);
    if(has_bundle) {
        agent_resource_put_request put;put.name="native-crash-smoke-receipt";
        put.scope=common_runtime_resource_scope::project;put.project_id=runtime.project_id;
        put.metadata.purpose="development_execution_receipt";put.lineage.derivation="development-execution-receipt:v1";
        put.text=json{{"schema","development-execution-receipt.v1"},{"source_snapshot",{{"resource_uri","smoke-source"},{"manifest_sha256","sha256:"+std::string(64,'0')}}},
            {"image","controlled-native-smoke"},{"artifacts",artifacts}}.dump();
        agent_resource_descriptor receipt;assert(store.put_text(put,receipt,error));
        const auto retained=agent_execute_native_crash(json{{"receipt_ref",receipt.uri}}.dump(),"auto","gdb","cdb.exe","",{},&runtime);
        if(!retained.ok) std::fprintf(stderr,"receipt-bound crash: %s %s\n",retained.failure_code.c_str(),retained.raw_diagnostic.c_str());
        assert(retained.ok);
        const auto report=json::parse(retained.output);assert(report["provenance"]["receipt_ref"]==receipt.uri);
        assert(report["signal_or_exception"]=="SIGSEGV");
        assert(!report["stack"].empty() && !report["stack"][0]["address"].get<std::string>().empty());
        std::puts(retained.output.c_str());
    }
#endif
    return 0;
}
