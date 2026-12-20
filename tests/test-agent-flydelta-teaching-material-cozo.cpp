#include "flydelta-teaching-material-store.h"
#include "agent/adaptation/flydelta/flydelta-material-pool.h"
#include <nlohmann/json.hpp>
#include <cozo_c.h>

#include <filesystem>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (false)

static common_flydelta_teaching_material_identity identity() {
    common_flydelta_teaching_material_identity value;
    value.model_profile_fingerprint = "model:v1";
    value.tokenizer_fingerprint = "tokenizer:v1";
    value.template_fingerprint = "template:v1";
    value.capture_layout_revision = "capture:v1";
    value.execution_context_fingerprint = "context:v1";
    value.scope_fingerprint = "scope:v1";
    value.verifier_revision = "verifier:v1";
    return value;
}

static common_flydelta_teaching_relation relation(const char * id) {
    common_flydelta_teaching_relation value;
    value.id = id;
    value.teaching_key = "dataset.grouped_sum.v1";
    value.source = common_adaptation_evidence_source::procedure_blueprint;
    value.behavior_key = "tool_choice/dataset/grouped_sum";
    value.scope.namespace_id = "local";
    value.scope.session_id = "session";
    value.task_fingerprint = std::string("task:") + id;
    value.baseline_ref = std::string("baseline:") + id;
    value.conditioned_ref = std::string("conditioned:") + id;
    value.control_ref = std::string("control:") + id;
    value.verifier_ref = "verifier:grouped-sum:v1";
    value.evidence_ref = std::string("evidence:") + id;
    value.status = common_flydelta_teaching_relation_status::resolved;
    value.baseline_origin = common_flydelta_teaching_origin::host_derived;
    value.conditioned_origin = common_flydelta_teaching_origin::host_derived;
    value.control_origin = common_flydelta_teaching_origin::host_counterfactual;
    value.confidence = 1.0f;
    value.host_approved = true;
    return value;
}

static bool query(int32_t database, const std::string & script, const std::string & parameters) {
    char * raw=cozo_run_query(database,script.c_str(),parameters.c_str(),false);
    if (!raw) return false;
    const auto value=nlohmann::ordered_json::parse(raw,nullptr,false);
    cozo_free_str(raw);
    return value.is_object() && value.value("ok",false);
}

static int legacy_migration(const std::filesystem::path & path) {
    using json=nlohmann::ordered_json;
    int32_t database=-1;
    char * open_error=cozo_open_db("sqlite",path.string().c_str(),"{}",&database);
    CHECK(open_error==nullptr);
    CHECK(query(database,":create agent_flydelta_teaching_material {store_id: String => payload_json: String}","{}"));
    std::vector<std::string> legacy_refs;
    for (int index=0; index<2; ++index) {
        auto profile=identity();profile.scope_fingerprint="legacy-scope:"+std::to_string(index);
        auto source=relation(index==0 ? "legacy:one" : "legacy:two");
        source.scope.namespace_id="legacy-namespace:"+std::to_string(index);
        source.scope.session_id="legacy-session:"+std::to_string(index);
        common_flydelta_teaching_material_store material;std::string error;
        CHECK(material.observe(source,profile,error));
        auto old=material.groups().front();old.model_wide=false;old.scope=source.scope;
        old.compatibility_key=flydelta_material_pool::compatibility_key(profile,true);
        old.group_ref=flydelta_material_pool::family_ref(old,true);legacy_refs.push_back(old.group_ref);
        auto snapshot=json::parse(common_flydelta_teaching_material_store_to_json(material));
        snapshot["schema_version"]=1;
        auto & group=snapshot["groups"][0];
        group["group_ref"]=old.group_ref;group["compatibility_key"]=old.compatibility_key;
        group["scope"]={{"namespace_id",source.scope.namespace_id},{"project_id",source.scope.project_id},{"session_id",source.scope.session_id}};
        group.erase("source_scopes");
        const json parameters={{"key",old.compatibility_key},{"payload",snapshot.dump()}};
        CHECK(query(database,"?[store_id,payload_json] <- [[$key,$payload]] :put agent_flydelta_teaching_material {store_id => payload_json}",parameters.dump()));
    }
    cozo_close_db(database);
    std::string error;
    auto runtime=make_agent_flydelta_teaching_material_runtime("cozo",path.string(),identity(),error);
    CHECK(runtime && error.empty());
    common_flydelta_teaching_material_group group;bool available=false;
    CHECK(runtime->resolve_group_for_family("dataset.grouped_sum.v1","tool_choice/dataset/grouped_sum",group,available,error));
    CHECK(available && group.relation_refs.size()==2 && group.legacy_group_refs.size()==2);
    const auto shared_ref=group.group_ref;
    for (const auto & ref:legacy_refs) CHECK(runtime->resolve_relation_set(ref,group,error));
    CHECK(runtime->observe_relation(relation("fresh:three"),error));
    runtime.reset();
    auto profile=identity();profile.scope_fingerprint="new-caller-scope";
    runtime=make_agent_flydelta_teaching_material_runtime("cozo",path.string(),profile,error);
    CHECK(runtime && error.empty());
    CHECK(runtime->resolve_relation_set(shared_ref,group,error));
    CHECK(group.model_wide && group.relation_refs.size()==3 && runtime->store().groups().size()==3);
    profile.model_profile_fingerprint="different-model";
    auto incompatible=make_agent_flydelta_teaching_material_runtime("cozo",path.string(),profile,error);
    CHECK(incompatible && incompatible->store().groups().empty());
    return 0;
}

int main() {
    namespace fs = std::filesystem;
    const fs::path path = fs::temp_directory_path() / "llama-agent-flydelta-teaching-material.cozo";
    std::error_code ignored;
    fs::remove(path, ignored);
    std::string error;
    auto runtime = make_agent_flydelta_teaching_material_runtime(
            "cozo", path.string(), identity(), error);
    CHECK(runtime && error.empty());
    CHECK(runtime->observe_relation(relation("one"), error));
    CHECK(runtime->observe_relation(relation("two"), error));
    const auto group_ref = runtime->store().groups().front().group_ref;
    CHECK(runtime->observe_trajectory(group_ref, "trajectory://one", error));
    CHECK(runtime->observe_trajectory(group_ref, "trajectory://two", error));
    CHECK(runtime->observe_layer_trajectory(group_ref, 4, "one", "trajectory://layer-four-one", error, "set:one"));
    CHECK(runtime->observe_layer_trajectory(group_ref, 4, "two", "trajectory://layer-four-two", error, "set:one"));
    CHECK(runtime->observe_layer_trajectory(group_ref, 5, "one", "trajectory://layer-five-one", error, "set:one"));

    runtime.reset();
    auto reopened = make_agent_flydelta_teaching_material_runtime(
            "cozo", path.string(), identity(), error);
    CHECK(reopened && error.empty());
    bool relation_ready = false;
    bool trajectory_ready = false;
    CHECK(reopened->inspect_group(group_ref, relation_ready, trajectory_ready, error));
    CHECK(relation_ready && trajectory_ready);
    CHECK(reopened->store().groups().front().trajectory_refs.size() == 2);
    common_flydelta_teaching_material_group layer_group;
    CHECK(reopened->resolve_layer_group(group_ref, 4, layer_group, error, "set:one"));
    CHECK(layer_group.trajectory_material_ready && layer_group.trajectory_refs.size() == 2);
    CHECK(reopened->resolve_layer_group(group_ref, 5, layer_group, error, "set:one"));
    CHECK(!layer_group.trajectory_material_ready);
    CHECK(reopened->resolve_layer_group(group_ref, 4, layer_group, error, "set:other"));
    CHECK(!layer_group.trajectory_material_ready);
    reopened.reset();
    fs::remove(path, ignored);
    const auto migration_path=path.string()+".legacy";
    fs::remove(migration_path,ignored);
    const int result=legacy_migration(migration_path);
    fs::remove(migration_path,ignored);
    return result;
}
