#include "agent-daemon-flydelta-internal.h"
#include "tools/agent/resource/agent-resource-store.h"

#include <memory>
#include <string>
#include <cstdio>

#define CHECK(condition) do { if (!(condition)) { std::fprintf(stderr, "check failed at line %d: %s (%s)\n", __LINE__, #condition, error.c_str()); return __LINE__; } } while (false)

int main() {
    using namespace agent_daemon_flydelta_internal;
    std::string error;

    auto source = std::make_shared<daemon_flydelta_resource_provider>();
    common_flydelta_oracle_evaluator_registration registration;
    registration.evaluator_ref = "test://oracle/placement";
    registration.evaluator_revision = "test-v1";
    registration.semantic_kind = "placement_game";
    source->oracle_registry.evaluators.push_back(registration);

    common_agent_scope scope;
    scope.namespace_id = "test-namespace";
    scope.project_id = "test-project";
    scope.session_id = "test-session";
    scope.turn_id = "test-turn";

    const auto scoped = daemon_flydelta_provider_for_scope(source, scope);
    CHECK(scoped != nullptr);
    CHECK(scoped.get() != source.get());
    CHECK(scoped->oracle_registry.evaluators.size() == 1);
    CHECK(scoped->oracle_registry.evaluators.front().evaluator_ref ==
        "test://oracle/placement");
    CHECK(scoped->oracle_registry.evaluators.front().evaluator_revision == "test-v1");
    CHECK(scoped->authority.namespace_id == "test-namespace");
    CHECK(scoped->authority.project_id == "test-project");
    CHECK(scoped->authority.session_id == "test-session");
    CHECK(scoped->authority.turn_id == "test-turn");
    auto blobs=std::make_shared<agent_in_memory_blob_store>();
    agent_catalogued_resource_store resources(blobs,std::make_unique<agent_in_memory_resource_catalog>());
    agent_resource_put_request put;
    put.name="source-context.json";put.mime_type="application/json";put.text="{\"source\":true}";
    put.scope=common_runtime_resource_scope::session;
    put.namespace_id="origin";put.project_id="origin-project";put.session_id="origin-session";put.turn_id="origin-turn";
    agent_resource_descriptor descriptor;
    CHECK(resources.put_text(put,descriptor,error));
    scoped->resources=&resources;
    agent_daemon_flydelta_internal::json parsed;
    CHECK(!daemon_flydelta_read_json(*scoped,descriptor.uri,parsed,error));
    common_flydelta_teaching_material_identity profile;
    profile.model_profile_fingerprint="model";profile.tokenizer_fingerprint="tokenizer";
    profile.template_fingerprint="template";profile.capture_layout_revision="layout";
    profile.execution_context_fingerprint="execution";profile.scope_fingerprint="scope";profile.verifier_revision="verifier";
    scoped->teaching_material_runtime=std::make_shared<common_flydelta_teaching_material_runtime>(profile);
    common_flydelta_teaching_relation relation;
    relation.id="relation:origin";relation.teaching_key="teaching";relation.behavior_key="behavior";
    relation.scope.namespace_id=put.namespace_id;relation.scope.project_id=put.project_id;
    relation.scope.session_id=put.session_id;relation.scope.turn_id=put.turn_id;
    relation.task_fingerprint="task";relation.baseline_ref=descriptor.uri;relation.conditioned_ref="resource:conditioned";
    relation.control_ref="resource:control";relation.verifier_ref="verifier:origin";relation.evidence_ref="evidence:origin";
    relation.source=common_adaptation_evidence_source::procedure_blueprint;
    relation.status=common_flydelta_teaching_relation_status::resolved;
    relation.baseline_origin=relation.conditioned_origin=common_flydelta_teaching_origin::host_derived;
    relation.control_origin=common_flydelta_teaching_origin::host_counterfactual;
    relation.host_approved=true;relation.confidence=1;
    CHECK(scoped->teaching_material_runtime->observe_relation(relation,error));
    // Registration alone does not grant ordinary resource reads.
    CHECK(!daemon_flydelta_read_json(*scoped,descriptor.uri,parsed,error));
    scoped->learning_material_group_ref=scoped->teaching_material_runtime->store().groups().front().group_ref;
    CHECK(daemon_flydelta_read_json(*scoped,descriptor.uri,parsed,error));
    CHECK(parsed.at("source").get<bool>());
    put.name="unrelated.json";put.text="{\"unrelated\":true}";
    agent_resource_descriptor unrelated;CHECK(resources.put_text(put,unrelated,error));
    CHECK(!daemon_flydelta_read_json(*scoped,unrelated.uri,parsed,error));
    CHECK(scoped->authority.namespace_id==scope.namespace_id);
    // A provider for another job never inherits the learning grant.
    CHECK(daemon_flydelta_provider_for_scope(scoped,scope)->learning_material_group_ref.empty());
    std::string text;
    CHECK(!resources.read_text(descriptor.uri,scoped->authority,1024,text,error));
    return 0;
}
