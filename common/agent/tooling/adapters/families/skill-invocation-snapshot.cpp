#include "skill-invocation-snapshot.h"
#include "agent/sandbox/source-snapshot.h"
#include "agent/tooling/adapters/support/adapter-support.h"
#include "base64.hpp"
#include "hash/hash.h"
#include <ctime>

using json = nlohmann::ordered_json;
namespace {
std::string hash(const std::string & data) { return hash_sha256_hex(data.data(), data.size()); }
}
bool common_prepare_skill_invocation_snapshot(const common_native_tool_bindings & bindings, const json & bundle, const json & invocation,
        const std::vector<agent_resource_descriptor> & inputs, size_t budget, agent_resource_descriptor & result, std::string & error) {
    auto & store=*bindings.resource_runtime.store;
    const auto authority=make_agent_resource_read_authority(bindings.resource_runtime,std::time(nullptr));
    const auto name="skill-invocation-"+hash(invocation.dump());
    std::vector<agent_resource_descriptor> existing;
    if(!store.list(authority,existing,error))return false;
    for(const auto & descriptor:existing) {
        if(descriptor.name!=name || descriptor.source_provider!="builtin.skill" || descriptor.source_tool!="skill.script.run" ||
            descriptor.mime_type!="application/vnd.llama-agent.code-source-snapshot+json")continue;
        std::string bytes;
        if(!store.read_text(descriptor.uri,authority,2*1024*1024,bytes,error))return false;
        const auto cached=json::parse(bytes,nullptr,false);common_agent_source_snapshot checked;
        if(!cached.is_object() || !cached.contains("invocation") || cached["invocation"]!=invocation ||
            !common_agent_parse_source_snapshot(bytes,checked,error)) {
            error="Retained skill invocation snapshot is invalid.";return false;
        }
        size_t bytes_total=0;
        for(const auto & file:checked.files) {
            if(file.bytes>budget-bytes_total) {error="Retained skill inputs exceed the current host limit.";return false;}
            bytes_total+=file.bytes;
        }
        result=descriptor;return true;
    }
    auto files=json::array();size_t total=0;
    const auto add=[&](const std::string & path,const std::string & data,const std::string & uri) {
        total+=data.size();
        files.push_back({{"path",path},{"resource_uri",uri},{"bytes",data.size()},
            {"sha256","sha256:"+hash(data)},{"permissions",0444}});
    };
    for(const auto & file:bundle.at("files")) {
        const auto path=file.at("path").get<std::string>();
        if(!inputs.empty() && (path=="__inputs" || path.rfind("__inputs/",0)==0)) {
            error="Skill uses the reserved __inputs directory; cannot stage additional inputs.";return false;
        }
        const auto data=base64::decode(file.at("content_base64").get<std::string>());
        if(hash(data)!=file.at("sha256")) {error="Skill file hash no longer matches its revision.";return false;}
        if(data.size()>budget-total) {error="Skill source exceeds the host input limit.";return false;}
        agent_resource_put_request put;put.name="skill-source-file-"+hash(data);
        put.mime_type="application/octet-stream";put.bytes=data;put.bytes_are_authoritative=true;
        put.scope=common_runtime_resource_scope::session;put.source_provider="builtin.skill";put.source_tool="skill.script.run";
        put.created_at=std::time(nullptr);apply_agent_resource_runtime(bindings.resource_runtime,put);
        agent_resource_descriptor stored;if(!store.put_bytes(put,stored,error))return false;
        add(path,data,stored.uri);
    }
    for(size_t i=0;i<inputs.size();++i) {
        std::string data;
        if(!store.read_bytes(inputs[i].uri,authority,budget,data,error))return false;
        if(data.size()!=inputs[i].size_bytes || data.size()>budget-total) {error="Skill invocation inputs exceed the host limit or were read incompletely.";return false;}
        add("__inputs/"+std::to_string(i),data,inputs[i].uri);
    }
    const auto manifest=json{{"schema","code-source-snapshot.v1"},{"source_kind","imported-skill"},
        {"complete",true},{"invocation",invocation},{"files",files}}.dump();
    common_agent_source_snapshot checked;
    if(!common_agent_parse_source_snapshot(manifest,checked,error))return false;
    agent_resource_put_request put;put.name=name;put.mime_type="application/vnd.llama-agent.code-source-snapshot+json";
    put.text=manifest;put.scope=common_runtime_resource_scope::session;put.created_at=std::time(nullptr);
    put.source_provider="builtin.skill";put.source_tool="skill.script.run";
    apply_agent_resource_runtime(bindings.resource_runtime,put);
    return store.put_text(put,result,error);
}
