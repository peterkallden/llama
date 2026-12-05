#pragma once

// One source, bounded text changes, one host review. Publication is sequential;
// rollback is conditional on unchanged published bytes, not crash atomicity.
#include "agent/tooling/adapters/support/adapter-support.h"
#include "agent/operation-review.h"
#include "hash/hash.h"
#include <filesystem>
#include <fstream>
#include <set>
#include <algorithm>
#include <vector>

namespace common_patch_group_detail {
inline bool read(const std::filesystem::path & path, bool & exists, std::string & bytes) {
    std::error_code error;
    exists=std::filesystem::exists(path,error);
    if(error) return false;
    bytes.clear(); if(!exists) return true;
    if(!std::filesystem::is_regular_file(path,error) || error || std::filesystem::file_size(path,error)>131072 || error) return false;
    std::ifstream stream(path,std::ios::binary);
    if(!stream) return false;
    bytes.assign(std::istreambuf_iterator<char>(stream),{});
    return !stream.bad() && bytes.size()<=131072;
}
}

template<class Prepare,class Resolve,class Write>
common_tool_execution_result common_workspace_patch_group(const common_native_tool_bindings & bindings,
        const common_adapter_json & request,Prepare prepare,Resolve resolve,Write write) {
    using json=common_adapter_json;
    namespace fs=std::filesystem;
    const auto fail=[](const std::string & code,const std::string & reason) {
        return common_adapter_failure("tool.workspace.patch."+code,common_tool_failure_class::policy,false,reason,reason);
    };
    if(common_agent_operation_review_policy(bindings.operation_reviews,"workspace.patch")==common_agent_operation_review_mode::deny)
        return fail("review_denied","Host policy denies this operation");
    if(request.contains("path") || request.contains("operations") || request.contains("expected_hash") || request.contains("based_on"))
        return fail("invalid_group","Group and single-file fields cannot be mixed");
    if(!bindings.resource_runtime.store) return fail("receipt_unavailable","Grouped changes require a resource store");
    if(!request["changes"].is_array() || request["changes"].empty() || request["changes"].size()>8)
        return fail("invalid_group","A group requires one to eight file changes");
    std::vector<fs::path> paths; json files=json::array();std::set<std::string> unique;
    std::string error,before_display,after_display;
    for(auto change:request["changes"]) {
        if(!change.is_object() || !change.contains("path") || !change["path"].is_string()) return fail("invalid_group","Invalid file change");
        fs::path path;
        if(!resolve(change["path"].template get<std::string>(),path,error)) return fail("invalid_path",error);
        const auto key=fs::weakly_canonical(path).generic_string();
        if(!unique.insert(key).second) return fail("invalid_group","Duplicate file path");
        bool exists;std::string bytes;
        if(!common_patch_group_detail::read(path,exists,bytes)) return fail("invalid_group","File is unreadable or exceeds 128 KiB");
        if(exists && !change.contains("expected_hash") && !change.contains("based_on")) return fail("invalid_group","Existing group files require based_on read evidence");
        if(exists && change.contains("expected_hash") && change.value("expected_hash",std::string{})!="sha256:"+hash_sha256_hex(bytes.data(),bytes.size()))
            return fail("conflict","Group expected_hash does not match exact file bytes");
        if(!exists && (!change.contains("operations") || change["operations"].size()!=1 || change["operations"][0].value("type",std::string{})!="create_file"))
            return fail("invalid_group","New group files require exactly one create_file operation");
        if(request.contains("source_snapshot_ref")) change["source_snapshot_ref"]=request["source_snapshot_ref"];
        auto prepared=prepare(change,true);if(!prepared.ok) return prepared;
        auto file=json::parse(prepared.output);
        if(file["after"].template get<std::string>().size()>131072) return fail("invalid_group","Prepared file exceeds 128 KiB");
        before_display+="--- "+file["path"].template get<std::string>()+"\n"+bytes+"\n";
        after_display+="+++ "+file["path"].template get<std::string>()+"\n"+file["after"].template get<std::string>()+"\n";
        paths.push_back(path);files.push_back(std::move(file));
    }
    const auto identity=json{{"root",fs::weakly_canonical(bindings.repository_root).generic_string()},
        {"source",bindings.project_source},{"arguments",request},{"files",files},
        {"policy",bindings.operation_review_policy_id},{"review_policy",bindings.operation_reviews}};
    const auto serialized=identity.dump();const auto group_id="patch-group-"+hash_sha256_hex(serialized.data(),serialized.size());
    const auto allowed=[&] {return !bindings.operation_dispatch_allowed || bindings.operation_dispatch_allowed();};
    if(!allowed()) return fail("review_denied","Operation cancelled or budget expired");
    const bool changed=std::any_of(files.begin(),files.end(),[](const auto & file){return file.value("changed",false);});
    common_agent_operation_review_result review;
    if(changed) {
        review=common_agent_review_operation(bindings.operation_review_state,
            common_agent_operation_review_policy(bindings.operation_reviews,"workspace.patch"),
            {"workspace.patch",identity,{{"path",group_id},{"before",before_display},{"after",after_display}}});
        if(review.status==common_agent_operation_review_status::waiting)
            return common_tool_execution_result::success(json{{"status","input_required"},{"review_fingerprint",review.fingerprint}}.dump());
        if(review.status!=common_agent_operation_review_status::permitted) return fail("review_denied",review.message);
    }
    // Revalidate all files after preparation/review before the first publication.
    for(size_t i=0;i<paths.size();++i) {
        bool exists;std::string bytes;
        if(!common_patch_group_detail::read(paths[i],exists,bytes) || exists!=files[i]["existed"].template get<bool>() || bytes!=files[i]["before"])
            return fail("conflict","Group input changed before publication");
    }
    json journal_refs=json::array();
    const auto journal=[&](const std::string & state,const std::vector<size_t> & published) {
        json record={{"schema","workspace-change-group-journal.v1"},{"group_id",group_id},
            {"status",state},{"files",files},{"published",published}};
        agent_resource_put_request put;put.name=group_id+"-journal.json";put.text=record.dump();
        put.mime_type="application/vnd.llama-agent.workspace-change-group-journal+json";
        put.scope=bindings.tool_scope.project_id.empty()?common_runtime_resource_scope::session:common_runtime_resource_scope::project;
        put.metadata.purpose="workspace_change_journal";put.source_provider="native";put.source_tool="workspace.patch";
        put.lineage.derivation="workspace-change-group-journal:v1";
        apply_agent_resource_runtime(bindings.resource_runtime,put);
        agent_resource_descriptor descriptor;
        if(!bindings.resource_runtime.store->put_text(put,descriptor,error)) return false;
        journal_refs.push_back(descriptor.uri);return true;
    };
    if(!journal("prepared",{})) return fail("receipt_failed","Cannot persist group preparation: "+error);
    if(!allowed() || (changed && review.dispatch && !review.dispatch())) return fail("review_denied","Approval no longer active");
    json outcomes=json::array();std::vector<size_t> published;
    bool failed=false,partial=false;
    for(size_t i=0;i<paths.size();++i) {
        if(!files[i].value("changed",false)) continue;
        bool exists;std::string bytes;
        if(!allowed() || !common_patch_group_detail::read(paths[i],exists,bytes) || exists!=files[i]["existed"].template get<bool>() || bytes!=files[i]["before"] ||
            !write(paths[i],files[i]["after"].template get<std::string>(),error)) {failed=true;break;}
        published.push_back(i);
        if(!journal("publishing",published)) {failed=true;break;}
    }
    const auto publication_error=error;
    if(failed) for(auto it=published.rbegin();it!=published.rend();++it) {
        const auto i=*it;bool exists;std::string bytes;
        bool restored=common_patch_group_detail::read(paths[i],exists,bytes) && exists && bytes==files[i]["after"];
        if(restored) {
            if(files[i]["existed"].template get<bool>()) restored=write(paths[i],files[i]["before"].template get<std::string>(),error);
            else {std::error_code ec;restored=fs::remove(paths[i],ec) && !ec;}
        }
        partial=partial || !restored;
        outcomes.push_back({{"path",files[i]["path"]},{"status",restored?"restored":"restore_failed"}});
    }
    for(size_t i=0;i<paths.size();++i) {
        bool exists;std::string bytes;
        const bool observed=common_patch_group_detail::read(paths[i],exists,bytes);
        files[i]["final_state"]=!observed?"unavailable":
            (exists==files[i]["existed"].template get<bool>() && bytes==files[i]["before"])?"original":
            (exists && bytes==files[i]["after"])?"applied":"external_change";
        if(observed) files[i]["observed_sha256"]=exists?json("sha256:"+hash_sha256_hex(bytes.data(),bytes.size())):json(nullptr);
    }
    const auto status=failed?(partial?"partial":"rolled_back"):(changed?"applied":"unchanged");
    json receipt={{"schema","workspace-change-group-receipt.v1"},{"group_id",group_id},{"status",status},
        {"source",bindings.project_source},{"source_snapshot_ref",request.value("source_snapshot_ref",json(nullptr))},
        {"files",files},{"recovery",outcomes},{"publication_error",publication_error},{"journal_refs",journal_refs}};
    if(review.user_approved) receipt["approval"]={{"fingerprint",review.fingerprint},{"authority","first_party_user"}};
    common_runtime_resource_ref resource;
    if(!bindings.resource_runtime.store) return fail("receipt_unavailable","Grouped changes require a resource store");
    agent_resource_put_request put;put.name=group_id+".json";put.text=receipt.dump();
    put.mime_type="application/vnd.llama-agent.workspace-change-group-receipt+json";
    put.scope=bindings.tool_scope.project_id.empty()?common_runtime_resource_scope::session:common_runtime_resource_scope::project;
    put.source_provider="native";put.source_tool="workspace.patch";
    put.metadata.purpose="workspace_change_receipt";put.lineage.derivation="workspace-change-group-receipt:v1";
    apply_agent_resource_runtime(bindings.resource_runtime,put);agent_resource_descriptor descriptor;
    if(!bindings.resource_runtime.store->put_text(put,descriptor,error)) return fail("receipt_failed","Group publication finished but receipt persistence failed: "+error);
    receipt.erase("files");json summary=json::array();
    for(auto file:files) {file.erase("before");file.erase("after");summary.push_back(std::move(file));}
    receipt["files"]=summary;receipt["receipt_uri"]=descriptor.uri;
    auto result=common_adapter_success_json(receipt);result.resource_refs.push_back(descriptor);
    if(failed) {
        auto failure=common_adapter_execution_failure("tool.workspace.patch."+std::string(status),
            "Group publication failed; inspect per-file recovery outcomes", "Group publication failed");
        failure.output=receipt.dump();failure.resource_refs=result.resource_refs;return failure;
    }
    return result;
}
