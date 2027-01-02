#include "tools/agent/daemon/agent-daemon-flydelta-internal.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "tools/agent/adaptation/flydelta/learning-source.h"
#include "tools/agent/runtime/agent-runtime-tooling.h"
#include "agent/tooling/catalog/tool-catalog.h"
#include "agent/tooling/schema/tool-schema-compact.h"

#include "agent/grounding/workflow-learning-contract.h"
#include "tools/agent/cli/agent-cli-runtime.h"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>

#define CHECK(condition) do { if (!(condition)) { std::cerr << __LINE__ << ": " << error << '\n'; return __LINE__; } } while (false)

using namespace agent_daemon_flydelta_internal;
using flydelta_json = agent_daemon_flydelta_internal::json;

int main() {
    std::string error;
    agent_catalogued_resource_store resources(std::make_shared<agent_in_memory_blob_store>(),
        std::make_unique<agent_in_memory_resource_catalog>());
    auto provider = std::make_shared<daemon_flydelta_resource_provider>();
    CHECK(!daemon_flydelta_factorized_wave_eligible(common_flydelta_experiment_phase::bootstrap, 4));
    CHECK(!daemon_flydelta_factorized_wave_eligible(common_flydelta_experiment_phase::shallow_controls, 4));
    CHECK(!daemon_flydelta_factorized_wave_eligible(common_flydelta_experiment_phase::deep_controls, 1));
    CHECK(daemon_flydelta_factorized_wave_eligible(common_flydelta_experiment_phase::deep_controls, 2));
    provider->resources = &resources;
    provider->host = std::make_shared<common_agent_server_context_host>();
    provider->n_predict = 512;
    provider->n_threads = 1;
    provider->model_n_embd = 2;
    provider->model_n_layers = 6;
    provider->model_profile_fingerprint = "model:seams";
    provider->capture_layout_revision = "layer-input:v1";
    provider->authority.namespace_id = "seams";
    provider->authority.session_id = "test";
    common_flydelta_teaching_relation relation;
    relation.id = "teaching://seams/relation";
    relation.teaching_key = "teaching:seams";
    relation.behavior_key = "behavior:seams";
    relation.evidence_ref = "evidence://seams/semantic-reference";
    common_flydelta_teaching_relation persisted_relation;
    CHECK(daemon_flydelta_persist_teaching_relation(
        &resources, provider->authority, relation, persisted_relation, error));
    std::string relation_text;
    CHECK(resources.read_text(persisted_relation.id, provider->authority,
        1024 * 1024, relation_text, error));
    CHECK(flydelta_json::parse(relation_text).value("evidence_ref", "") == relation.evidence_ref);
    provider->oracle_registry = common_flydelta_make_default_oracle_registry();
    common_agent_scope job_scope;
    job_scope.namespace_id = "seams";
    job_scope.session_id = "test";
    const auto scoped_provider = daemon_flydelta_provider_for_scope(provider, job_scope);
    CHECK(scoped_provider && scoped_provider->outcome_projection_cache == provider->outcome_projection_cache);
    common_flydelta_search_pipeline_result incomplete_result;
    CHECK(!daemon_flydelta_run_search_pipeline(provider, {}, {}, incomplete_result, error));
    CHECK(error.find("source evidence reference") != std::string::npos);
    const auto put = [&](const flydelta_json & value, std::string & uri) {
        agent_resource_put_request request;
        request.name = "fixture.json";
        request.mime_type = "application/json";
        request.text = value.dump();
        request.namespace_id = "seams";
        request.session_id = "test";
        request.scope = common_runtime_resource_scope::session;
        agent_resource_descriptor descriptor;
        if (!resources.put_text(request, descriptor, error)) return false;
        uri = descriptor.uri;
        return true;

    };
    common_tool_catalog catalog;
    common_tool_bootstrap_result bootstrap;
    CHECK(catalog.bootstrap("analysis", bootstrap, error));
    const auto * definition = catalog.find_definition("data.aggregate");
    CHECK(definition != nullptr);
    const std::string schema = common_tool_model_input_schema(*definition);
    const flydelta_json arguments = {{"dataset", "dataset://local/sales"}, {"group_by", {"region"}},
        {"measures", {{{"function", "sum"}, {"column", "amount"}}}}};
    const auto preferred = common_render_flat_tool_call("data.aggregate", schema, arguments.dump(), error);
    CHECK(!preferred.empty());
    common_flydelta_arm_request arm;
    arm.arm_id = "arm:seams";
    arm.fresh_context = true;
    arm.layer_indices = {2};
    arm.coefficients = {1};
    arm.alpha = 0.05f;
    arm.request_generation = true;
    arm.request_host_verification = true;
    CHECK(put({{"messages", {{{"role", "user"}, {"content", "Sum amount by region"}}}},
        {"model_tools", {{{"name", "data.aggregate"}, {"parameters", flydelta_json::parse(schema)}}}}}, arm.context_ref));
    CHECK(put({{"verification_mode", "normalized_call"},
        {"expected_decision", {{"name", "data.aggregate"}, {"arguments", arguments}}}}, arm.fixture_ref));
    provider->composed_directions["direction:seams"] = {{2, {1, 0}}};
    arm.intervention_ref = "direction:seams";
    common_agent_server_flydelta_binding binding;
    daemon_flydelta_bind_execution_callbacks(provider, {}, binding);
    common_agent_generation_request request;
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(request.options.n_predict == 512 && request.tools.empty());
    std::vector<common_chat_tool> schemas;
    CHECK(daemon_flydelta_parse_context(*provider, arm.context_ref, request, error, &schemas));
    CHECK(schemas.size() == 1 && request.tools.empty());
    const auto text_context_ref = arm.context_ref;
    {
        struct fixture_inference final : common_agent_inference {
            std::string answer;
            bool generate(const common_agent_generation_request &,common_agent_generation_result & out) override {
                out.content=answer;out.status=common_agent_generation_status::completed;
                out.stop_reason=common_agent_generation_stop_reason::eos;return true;
            }
        } inference;
        inference.answer=preferred;
        common_agent_request live_request;
        live_request.namespace_id="seams";live_request.session_id="test";live_request.turn_id="live-producer-fixture";
        live_request.prompt="Controlled integration case: sum amount by region.";
        common_chat_tool complete_tool;
        CHECK(common_tool_definition_to_chat_tool(*definition,complete_tool,error));
        const std::vector<common_chat_tool> live_tools{complete_tool};
        common_agent_runtime_tooling live_tooling;live_tooling.tools=live_tools;
        common_agent_generation_request input=request;
        input.options.n_predict=64;
        auto presentation_tools=live_tools;
        auto choice=COMMON_CHAT_TOOL_CHOICE_AUTO;
        CHECK(common_prepare_model_tool_output(common_agent_tool_output_format::compact_dsl,input.messages,presentation_tools,choice,error));
        input.tools=presentation_tools;input.tool_choice=choice;
        size_t verifications=0;
        daemon_flydelta_learning_contract contract;
        contract.namespace_id=live_request.namespace_id;contract.session_id=live_request.session_id;
        contract.turn_id=live_request.turn_id;contract.task_key="task:live-controlled";
        contract.family="family:live-controlled";contract.evidence_ref="evidence:independent-host-fixture";
        contract.source_class="controlled_experiment";contract.producer_split="evaluation";
        contract.verifier_json=flydelta_json{{"semantic_kind","dataset_operation"},
            {"oracle_ref","flydelta://oracle/dataset-operation"},{"oracle_revision","v1"},
            {"oracle_policy_revision","v1"},
            {"expected_decision",{{"name","data.aggregate"},{"arguments",arguments}}}}.dump();
        auto verifier=daemon_flydelta_contract_verifier([&](const common_agent_request &) {
            ++verifications; return std::optional<daemon_flydelta_learning_contract>(contract);
        });
        common_agent_tool_call expected;expected.name="data.aggregate";expected.arguments_json=arguments.dump();
        const auto success=common_tool_execution_result::success("Execution succeeded");
        auto direct=verifier(live_request,input,{},expected,success);
        CHECK(direct.host_verified && direct.passed && direct.producer_split=="evaluation");
        auto wrong=arguments;wrong["measures"][0]["function"]="max";
        expected.arguments_json=wrong.dump();
        direct=verifier(live_request,input,{},expected,success);
        CHECK(direct.host_verified && !direct.passed);
        auto other_turn=live_request;other_turn.turn_id="unrelated-turn";
        CHECK(!verifier(other_turn,input,{},expected,success).host_verified);
        const auto original_contract=contract.verifier_json;
        contract.verifier_json="{}";
        CHECK(!verifier(live_request,input,{},expected,success).host_verified);
        contract.verifier_json=original_contract;
        verifications=0;
        auto factory=daemon_flydelta_live_learning_factory(&resources,verifier,nullptr,{});
        auto observer=factory(live_request,live_tooling);
        common_agent_tool_call call;
        CHECK(common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl,preferred,live_tools,call,error));
        auto generated=agent_generate_observed(inference,input,live_tools,common_agent_tool_output_format::compact_dsl,observer);
        auto failed=common_tool_execution_result::failure("fixture.semantic_failure",common_tool_failure_class::execution,false,"Controlled failure");
        agent_observe_tool_execution(observer,call,failed);
        CHECK(verifications==0);
        common_chat_msg feedback; feedback.role="tool"; feedback.content="Controlled feedback from the failed execution.";
        input.messages.push_back(feedback);
        generated=agent_generate_observed(inference,input,live_tools,common_agent_tool_output_format::compact_dsl,observer);
        agent_observe_tool_execution(observer,call,common_tool_execution_result::success("host fixture succeeded"));
        CHECK(verifications==1);
        std::vector<agent_resource_descriptor> descriptors;
        CHECK(resources.list(provider->authority,descriptors,error));
        size_t verified=0;flydelta_json exported=flydelta_json::object();
        for (const auto & descriptor:descriptors) {
            std::string text;
            CHECK(resources.read_text(descriptor.uri,provider->authority,4*1024*1024,text,error));
            const auto payload=flydelta_json::parse(text,nullptr,false);
            if (!payload.is_object()) continue;
            exported[descriptor.uri]=payload;
            if (descriptor.metadata.purpose=="flydelta_verified_execution") {
                ++verified;CHECK(payload.at("host_approved")==true);
                CHECK(descriptor.source_provider=="flydelta" && descriptor.source_tool=="flydelta_verified_execution");
                CHECK(payload.at("learning_source").at("source_class")=="controlled_experiment");
                CHECK(payload.contains("failed_context_ref"));CHECK(!payload.contains("control_ref"));
            }
        }
        CHECK(verified==1);
        if (const char * output=std::getenv("ALC_NATIVE_LIVE_EXPORT")) { std::ofstream file(output);file<<exported.dump(2)<<'\n';CHECK(file.good()); }
        // JSON claiming approval is not a host verifier. Ordinary success is not a demonstration.
        auto unknown=daemon_flydelta_live_learning_factory(&resources,{},nullptr,{})(live_request,live_tooling);
        agent_generate_observed(inference,input,live_tools,common_agent_tool_output_format::compact_dsl,unknown);
        agent_observe_tool_execution(unknown,call,common_tool_execution_result::success(R"({"host_verified":true,"passed":true})"));
        std::vector<agent_resource_descriptor> after;
        CHECK(resources.list(provider->authority,after,error));CHECK(after.size()==descriptors.size());
        // An explicitly disabled tool-use policy cannot collect even verified examples.
        common_learning_domain_policy denied;denied.configured=true;
        auto disabled=daemon_flydelta_live_learning_factory(&resources,verifier,nullptr,denied)(live_request,live_tooling);
        agent_generate_observed(inference,input,live_tools,common_agent_tool_output_format::compact_dsl,disabled);
        agent_observe_tool_execution(disabled,call,common_tool_execution_result::success("success"));
        CHECK(resources.list(provider->authority,after,error));CHECK(after.size()==descriptors.size());CHECK(verifications==1);
    }


    {
        // Existing workflow requirements/proofs, with no custom learning verifier.
        common_agent_request turn;turn.namespace_id="seams";turn.session_id="test";
        turn.turn_id="workflow-source";turn.prompt="Use statistics.describe on dataset://orders to report count and mean of amount overall, without grouping.";
        common_chat_tool tool;
        CHECK(common_tool_definition_to_chat_tool(*catalog.find_definition("statistics.describe"),tool,error));
        std::vector<common_chat_tool> tools{tool};common_agent_runtime_tooling tooling;tooling.tools=tools;
        common_agent_generation_request input;input.options.n_predict=64;
        input.messages={{"user",turn.prompt}};input.tools=tools;
        input.tool_choice=COMMON_CHAT_TOOL_CHOICE_AUTO;
        CHECK(common_prepare_model_tool_output(common_agent_tool_output_format::compact_dsl,input.messages,input.tools,input.tool_choice,error));
        common_agent_tool_call call{"statistics.describe",R"({"dataset":"dataset://orders","columns":["amount"],"group_by":[]})"};
        common_agent_generation_result generated;generated.status=common_agent_generation_status::completed;
        generated.stop_reason=common_agent_generation_stop_reason::eos;
        generated.content=common_render_flat_tool_call(call.name,tool.parameters,call.arguments_json,error);
        CHECK(!generated.content.empty());
        CHECK(common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl,generated.content,tools,call,error));
        const std::string output=R"({"ok":true,"result":{"dataset":"dataset://orders","selected_columns":["amount"],"group_by":[],"columns":[{"name":"amount","count":3,"null_count":0,"min":10,"max":20,"mean":13.333333333333334,"stddev":4.714045207910317}],"groups":[],"scanned_rows":3,"scan_truncated":false}})";
        common_plan_state plan;plan.id="workflow-plan";plan.namespace_id=turn.namespace_id;
        plan.session_id=turn.session_id;plan.turn_id=turn.turn_id;
        plan.workflow_definition.emplace();plan.workflow_definition->workflow_ref="workflow://dataset/analysis";
        plan.workflow_definition->workflow_revision="v4";
        plan.workflow_definition->result_contracts={{call.name,"statistics.describe.v1"}};
        common_plan_step step;step.id="describe";step.status=common_plan_step_status::active;
        step.tool_call=common_plan_tool_call{call.name,call.arguments_json};
        step.tool_call->result_requirement_json=flydelta_json{{"schema","analysis-result.v1"},{"profile","statistics.describe.v1"},
            {"workflow",plan.workflow_definition->workflow_ref},{"workflow_revision","v4"},
            {"value",{{"dataset","dataset://orders"},{"columns",{"amount"}},{"measures",{"count","mean"}},
                {"group_by",flydelta_json::array()},{"coverage","complete"}}}}.dump();
        plan.steps={step};
        for (auto phase:{common_plan_verification_phase::before_tool,common_plan_verification_phase::after_tool}) {
            const auto checked=common_agent_verify_workflow(turn,plan,phase,step.id,call.arguments_json,
                phase==common_plan_verification_phase::before_tool ? "{}" : output,call.name);
            CHECK(checked.passed && checked.records.size()==1);
            plan.observations.push_back({"proof:"+std::to_string(plan.observations.size()),"workflow_verification",checked.records[0].dump(),1.0f});
        }
        plan.steps[0].status=common_plan_step_status::completed;
        plan.observations.push_back({"tool:describe:statistics.describe",call.name,output,1.0f});
        auto factory=daemon_flydelta_live_learning_factory(&resources,{},nullptr,{},"controlled_experiment");
        const auto count_sources=[&]() {
            std::vector<agent_resource_descriptor> descriptors;size_t count=0;
            if (!resources.list(provider->authority,descriptors,error)) return size_t(-1);
            for(const auto & d:descriptors)if(d.metadata.purpose=="flydelta_verified_execution")++count;
            return count;
        };
        const auto run=[&](const common_plan_state & saved,const std::string & result,bool twice=false) {
            auto observer=factory(turn,tooling);
            observer->generation(input,generated,tools,common_agent_tool_output_format::compact_dsl);
            observer->execution(call,common_tool_execution_result::success(result));
            if(twice){observer->generation(input,generated,tools,common_agent_tool_output_format::compact_dsl);observer->execution(call,common_tool_execution_result::success(result));}
            observer->completed(saved);observer->completed(saved);
        };
        const auto original=count_sources();
        auto changed=plan;changed.turn_id="other-turn";run(changed,output);CHECK(count_sources()==original);
        changed=plan;changed.observations.erase(changed.observations.begin());run(changed,output);CHECK(count_sources()==original);
        changed=plan;auto proof=flydelta_json::parse(changed.observations[0].summary);proof["status"]="failed";
        changed.observations[0].summary=proof.dump();run(changed,output);CHECK(count_sources()==original);
        auto incomplete=flydelta_json::parse(output);incomplete["result"]["columns"][0].erase("mean");
        run(plan,incomplete.dump());CHECK(count_sources()==original);
        run(plan,output,true);CHECK(count_sources()==original);
        run(plan,output);CHECK(count_sources()==original+1);

        auto generic=plan;generic.workflow_definition->result_contracts.clear();generic.observations.clear();
        common_plan_verification_check selected;selected.id="dataset-bound";selected.tool_name=call.name;
        selected.operation=common_plan_verification_operation::equal;selected.left.source="arguments";selected.left.pointer="/dataset";
        selected.right.literal_json="\"dataset://orders\"";
        common_plan_verification_check rows;rows.id="one-column";rows.tool_name=call.name;rows.phase=common_plan_verification_phase::after_tool;
        rows.operation=common_plan_verification_operation::count;rows.left.source="result";rows.left.pointer="/result/columns";rows.right.literal_json="1";
        generic.workflow_definition->verification_checks={selected,rows};
        for(auto phase:{common_plan_verification_phase::before_tool,common_plan_verification_phase::after_tool}) {
            const auto checked=common_agent_verify_workflow(turn,generic,phase,step.id,call.arguments_json,
                phase==common_plan_verification_phase::before_tool?"{}":output,call.name);
            CHECK(checked.passed && checked.records.size()==1);
            auto record=checked.records[0];record["step_id"]=step.id;
            generic.observations.push_back({"generic-proof:"+std::to_string(generic.observations.size()),"workflow_verification",record.dump(),1.0f});
        }
        generic.observations.push_back({"tool:describe:statistics.describe",call.name,output,1.0f});
        auto missing_generic=generic;missing_generic.observations.erase(missing_generic.observations.begin());
        const auto generic_start=count_sources();run(missing_generic,output);CHECK(count_sources()==generic_start);
        run(generic,output);CHECK(count_sources()==generic_start+1);

        auto answer_plan=plan;answer_plan.workflow_definition->require_declared_claims=true;
        const auto handles=common_agent_workflow_claim_handles(turn,answer_plan);CHECK(handles.size()==2);
        const std::string answer_text="Count is 3 and mean is 13.333333333333334.";
        const std::string draft="answer: "+answer_text+"\nclaim: E1\nvalue: 3\nclaim: E2\nvalue: 13.333333333333334";
        std::string parsed_answer;flydelta_json claims;
        CHECK(common_agent_parse_grounded_draft(draft,false,parsed_answer,claims,error));
        std::vector<common_agent_research_verification_claim> verified;
        const auto declared=common_agent_verify_declared_claims(claims,handles,verified);CHECK(declared.passed);
        answer_plan.observations.push_back({"declared-proof","workflow_verification",flydelta_json{{"kind","declared_numeric_claims"},
            {"status","passed"},{"step_id","answer"},{"claims",declared.records}}.dump(),1.0f});
        const auto final_checks=common_agent_verify_workflow(turn,answer_plan,common_plan_verification_phase::before_answer,
            "answer","{}",flydelta_json{{"answer",answer_text},{"claims",claims},{"verified_claims",declared.records}}.dump());
        CHECK(final_checks.passed);
        for(auto record:final_checks.records){record["step_id"]="answer";answer_plan.observations.push_back({
            "answer-proof:"+std::to_string(answer_plan.observations.size()),"workflow_verification",record.dump(),1.0f});}
        struct answer_inference final:common_agent_inference {
            std::string text;
            bool generate(const common_agent_generation_request &,common_agent_generation_result & out)override{
                out.content=text;out.status=common_agent_generation_status::completed;out.stop_reason=common_agent_generation_stop_reason::eos;return true;
            }
        } answer_backend;
        const auto run_answer=[&](const std::string & raw,const common_plan_state & saved,const std::string & accepted) {
            auto observer=factory(turn,tooling);answer_backend.text=raw;
            common_agent_generation_config config;config.n_predict=128;config.learning_producer=observer;
            auto executor=make_llama_cli_action_executor(answer_backend,config);
            const auto produced=executor->generate_draft_result(turn,saved,{},error);if(produced.content!=common_agent_attach_grounded_evidence(raw,handles))return false;
            common_agent_result result;result.response=accepted;
            observer->completed(saved,&result);observer->completed(saved,&result);
            return true;
        };
        const auto answer_start=count_sources();
        CHECK(run_answer("answer: "+answer_text+"\nclaim: E1\nvalue: 42",answer_plan,answer_text));CHECK(count_sources()==answer_start);
        CHECK(run_answer("answer: "+answer_text+"\nclaim: E1\nvalue: 3",answer_plan,answer_text));CHECK(count_sources()==answer_start);
        CHECK(run_answer(draft,answer_plan,"Unrelated accepted text"));CHECK(count_sources()==answer_start);
        auto no_claim_proof=answer_plan;no_claim_proof.observations.erase(no_claim_proof.observations.end()-2);
        CHECK(run_answer(draft,no_claim_proof,answer_text));CHECK(count_sources()==answer_start);
        CHECK(run_answer(draft,answer_plan,common_agent_attach_grounded_evidence(draft,handles)));CHECK(count_sources()==answer_start+1);
        if(const char * path=std::getenv("ALC_NATIVE_GENERAL_EXPORT")) {
            std::vector<agent_resource_descriptor> descriptors;CHECK(resources.list(provider->authority,descriptors,error));
            flydelta_json values=flydelta_json::object();
            for(const auto & descriptor:descriptors){std::string text;CHECK(resources.read_text(descriptor.uri,provider->authority,4*1024*1024,text,error));
                values[descriptor.uri]=flydelta_json::parse(text);}
            std::ofstream file(path);file<<values.dump(2)<<'\n';CHECK(file.good());
        }
        if(const char * path=std::getenv("ALC_NATIVE_WORKFLOW_EXPORT")) {
            std::vector<agent_resource_descriptor> descriptors;CHECK(resources.list(provider->authority,descriptors,error));
            flydelta_json values=flydelta_json::object();
            for(const auto & descriptor:descriptors){std::string text;CHECK(resources.read_text(descriptor.uri,provider->authority,4*1024*1024,text,error));
                values[descriptor.uri]=flydelta_json::parse(text);}
            std::ofstream file(path);file<<values.dump(2)<<'\n';CHECK(file.good());
        }
        // The production host binds a model-facing dN decision to canonical
        // execution arguments. Keep that association and replay only its exact
        // authorized transformation, without accepting invented aliases.
        auto alias_generated = generated;
        common_agent_tool_call alias_call{call.name,R"({"dataset":"d1","columns":["amount"],"group_by":[]})"};
        alias_generated.content=common_render_flat_tool_call(alias_call.name,tool.parameters,alias_call.arguments_json,error);
        CHECK(!alias_generated.content.empty());
        CHECK(common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl,alias_generated.content,tools,alias_call,error));
        const auto alias_start=count_sources();
        auto without_binding=factory(turn,tooling);
        without_binding->generation(input,alias_generated,tools,common_agent_tool_output_format::compact_dsl);
        without_binding->execution(call,common_tool_execution_result::success(output));
        without_binding->completed(plan);CHECK(count_sources()==alias_start);
        auto bound=factory(turn,tooling);
        bound->generation(input,alias_generated,tools,common_agent_tool_output_format::compact_dsl);
        agent_observe_tool_binding(bound,alias_call,call);
        bound->execution(call,common_tool_execution_result::success(output));
        bound->completed(plan);CHECK(count_sources()==alias_start+1);
        std::vector<agent_resource_descriptor> bound_rows;CHECK(resources.list(provider->authority,bound_rows,error));
        bool verified_binding=false;
        for(const auto & descriptor:bound_rows) {
            if(descriptor.metadata.purpose!="flydelta_learning_verifier")continue;
            std::string text;CHECK(resources.read_text(descriptor.uri,provider->authority,1024*1024,text,error));
            auto spec=flydelta_json::parse(text);
            if(!spec.contains("decision_binding"))continue;
            common_agent_grounding_result checked;
            CHECK(common_agent_verify_learning_result_decision(spec,alias_call,checked) && checked.passed);
            auto changed_alias=alias_call;changed_alias.arguments_json=R"({"dataset":"d2","columns":["amount"],"group_by":[]})";
            CHECK(!common_agent_verify_learning_result_decision(spec,changed_alias,checked) || !checked.passed);
            spec["decision_binding"]["execution_call"]["arguments"]["dataset"]="dataset://unobserved";
            CHECK(!common_agent_verify_learning_result_decision(spec,alias_call,checked));
            verified_binding=true;
        }
        CHECK(verified_binding);

        auto extension=factory(turn,tooling);
        extension->generation(input,alias_generated,tools,common_agent_tool_output_format::compact_dsl);
        agent_observe_tool_binding(extension,alias_call,call);
        auto extended_call=call;auto extended_args=flydelta_json::parse(call.arguments_json);
        extended_args["max_scan_rows"]=64;extended_call.arguments_json=extended_args.dump();
        auto wrong_call=extended_call;auto wrong_args=extended_args;wrong_args["dataset"]="dataset://unobserved";
        wrong_call.arguments_json=wrong_args.dump();
        const auto resource_count=bound_rows.size();
        extension->execution(wrong_call,common_tool_execution_result::failure("invalid",common_tool_failure_class::validation,true,"invalid"));
        CHECK(resources.list(provider->authority,bound_rows,error));CHECK(bound_rows.size()==resource_count);
        extension->execution(extended_call,common_tool_execution_result::failure("invalid",common_tool_failure_class::validation,true,"invalid"));
        CHECK(resources.list(provider->authority,bound_rows,error));
        bool retained_extension=false;
        for(const auto & descriptor:bound_rows) {
            if(descriptor.metadata.purpose!="flydelta_observed_recovery")continue;
            std::string text;CHECK(resources.read_text(descriptor.uri,provider->authority,1024*1024,text,error));
            const auto event=flydelta_json::parse(text);
            if(!event.contains("decision_binding"))continue;
            const auto & args=event["decision_binding"]["execution_call"]["arguments"];
            if(args.value("max_scan_rows",0)!=64)continue;
            CHECK(args["dataset"]=="dataset://orders" && !event["host_approved"].get<bool>());
            retained_extension=true;
        }
        CHECK(retained_extension);


    }

    CHECK(put({{"messages", {{{"role", "user"}, {"content", "Sum amount by region"}}}},
        {"tools", {{{"name", "data.aggregate"}, {"parameters", flydelta_json::parse(schema)}}}},
        {"tool_choice", "required"}}, arm.context_ref));
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(request.tools.size() == 1 && request.tool_choice == COMMON_CHAT_TOOL_CHOICE_REQUIRED);
    CHECK(put({{"prompt", "Sum amount by region"}, {"tools", flydelta_json::array()},
        {"model_tools", flydelta_json::array()}}, arm.context_ref));
    CHECK(!binding.prepare_arm(arm, request, error));
    arm.context_ref = text_context_ref;
    arm.request_generation = arm.request_host_verification = false;
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(request.options.n_predict == 0);
    arm.request_generation = arm.request_host_verification = true;
    arm.max_generated_tokens = 100;
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(request.options.n_predict == 100);
    arm.max_generated_tokens = 0;
    arm.apply_overlay = true;
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(request.flydelta_activation != nullptr);
    arm.coefficients = {-1};
    CHECK(common_flydelta_arm_request_validate(arm, error));
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(request.flydelta_activation->sparse_overlay.data.front() < 0);
    arm.coefficients = {1};

    // Controlled backend observations exercise real daemon callbacks, not a
    // claim about model quality or real GPU application.
    common_agent_generation_result generated;
    generated.status = common_agent_generation_status::completed;
    generated.stop_reason = common_agent_generation_stop_reason::eos;
    generated.content = preferred;
    common_flydelta_arm_result result;
    CHECK(!binding.finalize_arm(arm, generated, result, error));
    generated.flydelta_runtime.applied = true;
    CHECK(!binding.finalize_arm(arm, generated, result, error));
    generated.flydelta_runtime.artifact_id = arm.arm_id;
    CHECK(binding.finalize_arm(arm, generated, result, error));
    CHECK(result.executed && result.host_evaluated && result.verifier_known && result.verifier_passed);
    const auto good = result;
    auto bad = good;
    bad.verifier_passed = false;
    CHECK(daemon_flydelta_classify_arm_pair(bad, good) == common_flydelta_counterfactual_outcome::helped);
    CHECK(daemon_flydelta_classify_arm_pair(good, bad) == common_flydelta_counterfactual_outcome::harmed);
    CHECK(daemon_flydelta_classify_arm_pair(good, good) == common_flydelta_counterfactual_outcome::neutral);
    CHECK(daemon_flydelta_classify_arm_pair(bad, bad) == common_flydelta_counterfactual_outcome::unknown);
    generated.stop_reason = common_agent_generation_stop_reason::limit;
    CHECK(binding.finalize_arm(arm, generated, result, error));
    CHECK(!result.host_evaluated && !result.verifier_known && !result.verifier_passed);
    CHECK(result.verifier_violation_code == "generation_token_budget_exhausted");
    CHECK(daemon_flydelta_classify_arm_pair(result, good) == common_flydelta_counterfactual_outcome::unknown);
    arm.request_generation = false;
    arm.request_host_verification = false;
    CHECK(binding.finalize_arm(arm, generated, result, error));
    CHECK(!result.host_evaluated && result.verifier_violation_code.empty());
    arm.request_generation = true;
    arm.request_host_verification = true;
    generated.stop_reason = common_agent_generation_stop_reason::eos;

    common_flydelta_experiment_fixture fixture;
    fixture.schema_version = 1;
    fixture.id = "fixture:seams";
    fixture.task_fingerprint = "task";
    fixture.model_profile_fingerprint = "model";
    fixture.tokenizer_fingerprint = "tokenizer";
    fixture.template_fingerprint = "template";
    fixture.execution_context_fingerprint = "execution";
    fixture.verifier_revision = "verifier";
    common_flydelta_direction_candidate direction;
    direction.layer_index = 2;
    direction.values = {1, 0};
    direction.source_samples = direction.retained_samples = 6;
    direction.median_alignment = 1;
    direction.experimental_only = true;
    common_flydelta_deep_search_config config;
    config.max_rank = config.max_directions = config.full_generation_top_k = 1;
    config.coefficients.max_candidates = 4;
    const auto runner = [&](bool full) {
        return [&, full](const common_flydelta_experiment_fixture &, const common_flydelta_low_rank_basis &,
                const std::vector<float> & coefficients, bool overlay,
                common_flydelta_counterfactual_trial & trial, common_flydelta_decision_margin & margin,
                common_flydelta_representation_diagnostics & geometry, bool & available, std::string & callback_error) {
            auto actual_arm = arm;
            actual_arm.apply_overlay = overlay;
            actual_arm.request_host_verification = full;
            actual_arm.request_generation = full;
            auto observation = generated;
            observation.content = overlay && coefficients.front() > 0 ? preferred : "open! missing.tool";
            common_flydelta_arm_result actual;
            if (!binding.finalize_arm(actual_arm, observation, actual, callback_error)) return false;
            trial = {};
            trial.executed = actual.executed;
            trial.overlay_applied = actual.overlay_applied;
            trial.host_evaluated = actual.host_evaluated;
            trial.verifier_known = actual.verifier_known;
            trial.passed = actual.verifier_passed;
            trial.quality = actual.verifier_passed ? 1 : 0;
            trial.evidence_ref = "evidence:controlled-backend";
            margin = {};
            margin.available = true;
            margin.positive_token_count = margin.negative_token_count = 1;
            margin.positive_total_logprob = coefficients.front();
            geometry = {};
            available = false;
            return true;
        };
    };
    common_flydelta_deep_search_result search;
    CHECK(common_flydelta_run_deep_search(fixture, config, {{direction, true, 1}}, runner(false), runner(true), search, error));
    CHECK(search.coefficient_selection.selected);
    const auto & winner = search.coefficient_trials.at(search.coefficient_selection.trial_index);
    CHECK(winner.outcome == common_flydelta_counterfactual_outcome::helped);
    common_flydelta_intervention_region_trial region;
    CHECK(common_flydelta_coefficient_trial_to_region(winner, search.basis, region, error));
    CHECK(region.host_evaluated && region.verifier_known && region.candidate.total_scale > 0);

    std::string reference;
    CHECK(daemon_flydelta_register_composed_direction(provider, arm.intervention_ref, search.basis,
        {-0.05f}, reference, error));
    provider->composed_directions.clear();
    std::vector<common_flydelta_basis_direction> reloaded;
    CHECK(daemon_flydelta_parse_directions(*provider, reference, reloaded, error));
    CHECK(reloaded.size() == 1 && reloaded.front().values.front() < 0);
    common_flydelta_low_rank_basis rank_two = search.basis;
    rank_two.vectors = {{1, 0}, {0, 1}};
    CHECK(daemon_flydelta_register_composed_direction(provider, reference, rank_two, {0.03f, -0.04f}, reference, error));
    provider->composed_directions.clear();
    CHECK(daemon_flydelta_parse_directions(*provider, reference, reloaded, error));
    CHECK(std::abs(reloaded.front().values[0] - 0.6f) < 1e-6f);
    CHECK(std::abs(reloaded.front().values[1] + 0.8f) < 1e-6f);
    provider->model_n_embd = 4;
    auto rank_four = rank_two;
    rank_four.dimension = 4;
    rank_four.vectors = {{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    CHECK(daemon_flydelta_register_composed_direction(provider, reference, rank_four,
        {0.01f, -0.02f, 0.02f, -0.01f}, reference, error));
    provider->composed_directions.clear();
    CHECK(daemon_flydelta_parse_directions(*provider, reference, reloaded, error));
    const float strength = std::sqrt(0.001f);
    CHECK(std::abs(reloaded.front().values[0] * strength - 0.01f) < 1e-6f);
    CHECK(std::abs(reloaded.front().values[3] * strength + 0.01f) < 1e-6f);
    // Exercise the real resource adapter and synthesis across two layer-local
    // realizations. These captures are controlled fixtures, not model proof.
    provider->model_n_embd = 2;
    provider->lifecycle_store = std::make_shared<common_learning_in_memory_lifecycle_store>();
    common_flydelta_teaching_material_identity material_identity;
    material_identity.model_profile_fingerprint = "model:seams";
    material_identity.tokenizer_fingerprint = "tokenizer:seams";
    material_identity.template_fingerprint = "template:seams";
    material_identity.capture_layout_revision = "layer-input:v1";
    material_identity.execution_context_fingerprint = "context:seams";
    material_identity.scope_fingerprint = "scope:seams";
    material_identity.verifier_revision = "verifier:seams";
    provider->teaching_material_runtime = std::make_shared<common_flydelta_teaching_material_runtime>(material_identity);
    common_flydelta_evaluator_config localization_config;
    common_flydelta_evaluator_callbacks localization_callbacks;
    CHECK(daemon_flydelta_register_evaluator(provider, localization_config, localization_callbacks, error));
    common_flydelta_experiment_job scoped_job;
    scoped_job.id = "job:scope-state";
    scoped_job.seed.scope = job_scope;
    common_flydelta_bootstrap_zoom_state scoped_state;
    scoped_state.behavior_key = "behavior:scope-state";
    scoped_state.model_profile_fingerprint = "model:seams";
    scoped_state.capture_layout_revision = "layer-input:v1";
    scoped_state.anchor_layer = 2;
    scoped_state.local_layers = {2};
    scoped_state.selected_scale = 0.1f;
    std::string bootstrap_ref;
    CHECK(localization_callbacks.persist_bootstrap_zoom_state_for_job(
        scoped_job, scoped_state, bootstrap_ref, error));
    common_flydelta_experiment_plan scoped_plan;
    scoped_plan.continuation.region.layer_indices = {2};
    scoped_plan.continuation.region.anchor_layer_index = 2;
    scoped_plan.continuation.region.total_scale = 0.1f;
    scoped_plan.continuation.region.per_layer_scale = 0.1f;
    std::string orchestration_ref;
    CHECK(localization_callbacks.persist_search_orchestration_state_for_job(
        scoped_job, scoped_plan, {}, orchestration_ref, error));
    provider->bootstrap_state_by_continuation.clear();
    provider->bootstrap_state_by_orchestration_ref.clear();
    common_flydelta_experiment_plan reloaded_plan;
    common_flydelta_utility_history reloaded_history;
    CHECK(localization_callbacks.resolve_search_orchestration_state_for_job(
        scoped_job, orchestration_ref, reloaded_plan, reloaded_history, error));
    CHECK(provider->bootstrap_state_by_orchestration_ref.at(orchestration_ref) == bootstrap_ref);
    auto other_job = scoped_job;
    other_job.seed.scope.session_id = "other";
    CHECK(!localization_callbacks.resolve_search_orchestration_state_for_job(
        other_job, orchestration_ref, reloaded_plan, reloaded_history, error));
    provider->resolve_bootstrap_zoom_state_for_job = [](const auto &, const std::string & ref,
            common_flydelta_bootstrap_zoom_state & state, std::string & callback_error) {
        callback_error.clear();
        if (ref != "state:seams-origin") return false;
        state.behavior_key = "behavior:seams";
        state.model_profile_fingerprint = "model:seams";
        state.capture_layout_revision = "layer-input:v1";
        state.anchor_layer = 2;
        state.local_layers = {2};
        state.surface_revision = 1;
        return true;
    };
    std::vector<std::string> relation_refs;
    for (size_t index = 0; index < 2; ++index) {
        common_flydelta_teaching_relation input;
        input.id = "semantic:relation:" + std::to_string(index);
        input.teaching_key = "concept:seams";
        input.behavior_key = "behavior:seams";
        input.source = common_adaptation_evidence_source::user_taught_concept;
        input.scope = job_scope;
        if (index == 1) {
            input.scope.namespace_id = "other-learning-source";
            input.scope.project_id = "other-project";
            input.scope.session_id = "other-session";
        }
        auto source_provider = daemon_flydelta_provider_for_scope(provider, input.scope);
        input.task_fingerprint = "task:relation:" + std::to_string(index);
        input.baseline_ref = "baseline:relation";
        input.conditioned_ref = "conditioned:relation";
        input.control_ref = "control:relation";
        input.verifier_ref = "verifier:relation";
        input.evidence_ref = "evidence:relation";
        input.status = common_flydelta_teaching_relation_status::resolved;
        input.baseline_origin = common_flydelta_teaching_origin::host_derived;
        input.conditioned_origin = common_flydelta_teaching_origin::host_derived;
        input.control_origin = common_flydelta_teaching_origin::host_counterfactual;
        input.confidence = 1.0f;
        input.host_approved = true;
        common_flydelta_teaching_relation stored;
        CHECK(daemon_flydelta_persist_teaching_relation(&resources, source_provider->authority, input, stored, error));
        CHECK(stored.id != input.id);
        CHECK(provider->teaching_material_runtime->observe_relation(stored, error));
        relation_refs.push_back(stored.id);
    }
    const auto material_group = provider->teaching_material_runtime->store().groups().front();
    CHECK(provider->teaching_material_runtime->store().groups().size() == 1);
    CHECK(material_group.relation_refs.size() == 2);
    daemon_flydelta_concept_relation_material unrelated_scope_source;
    CHECK(!daemon_flydelta_parse_teaching_relation(*provider, relation_refs.back(), unrelated_scope_source, error));
    // Host fixture setup uses the exact registered pool, as the admitted worker does.
    provider->learning_material_group_ref = material_group.group_ref;
    common_flydelta_experiment_job localization_job;
    localization_job.id = "job:localization";
    localization_job.kind = common_flydelta_experiment_job_kind::concept_synthesis;
    localization_job.seed.scope = job_scope;
    localization_job.seed.model_profile_fingerprint = material_identity.model_profile_fingerprint;
    localization_job.seed.tokenizer_fingerprint = material_identity.tokenizer_fingerprint;
    localization_job.seed.template_fingerprint = material_identity.template_fingerprint;
    localization_job.seed.execution_context_fingerprint = material_identity.execution_context_fingerprint;
    localization_job.seed.behavior_key = "behavior:seams";
    localization_job.seed.baseline_ref = "baseline:experiment";
    localization_job.seed.verifier_ref = "verifier:experiment";
    localization_job.teaching_material_group_ref = material_group.group_ref;
    localization_job.concept_localization.capture_set_ref = "challenge:seams";
    localization_job.concept_localization.origin_state_ref = "state:seams-origin";
    localization_job.concept_localization.origin_direction_ref = "direction:origin";
    localization_job.concept_localization.layers = {2, 4};
    localization_job.concept_localization.max_capture_model_calls = 12;
    const auto material_key = common_flydelta_concept_localization_material_key(localization_job);
    for (int32_t layer : {2, 4}) {
        for (const auto & relation_ref : relation_refs) {
            daemon_flydelta_concept_relation_material material;
            CHECK(daemon_flydelta_parse_teaching_relation(*provider, relation_ref, material, error));
            material.relation_resource_ref = relation_ref;
            material.layer_index = layer;
            material.capture_set_ref = material_key;
            material.capture_identity = material_identity;
            common_flydelta_hidden_state_capture baseline;
            baseline.captured = true;
            baseline.model_profile_fingerprint = provider->model_profile_fingerprint;
            baseline.capture_layout_revision = provider->capture_layout_revision;
            baseline.layer_indices = {static_cast<uint32_t>(layer)};
            baseline.n_embd = 2;
            baseline.token_index = 0;
            baseline.position = common_flydelta_capture_position::generation_boundary;
            baseline.values = {0.1f, 0.2f};
            auto control = baseline;
            auto conditioned = baseline;
            conditioned.values[layer == 2 ? 0 : 1] += 1.0f;
            std::string trajectory_ref;
            CHECK(daemon_flydelta_persist_concept_trajectory(provider, material, material_group.group_ref,
                "job:capture", "capture:baseline", "capture:conditioned", "capture:control",
                baseline, conditioned, control, true, false, "", {}, trajectory_ref, error));
            CHECK(provider->teaching_material_runtime->observe_layer_trajectory(material_group.group_ref,
                layer, relation_ref, trajectory_ref, error, material_key));
        }
    }
    provider->learning_material_group_ref.clear();
    auto snapshot = common_flydelta_teaching_material_store_to_json(provider->teaching_material_runtime->store());
    common_flydelta_teaching_material_store reloaded_material;
    CHECK(common_flydelta_teaching_material_store_from_json(snapshot, reloaded_material, error));
    provider->teaching_material_runtime->store() = std::move(reloaded_material);
    std::vector<common_flydelta_concept_candidate> local_candidates;
    std::string scan_ref;
    CHECK(daemon_flydelta_run_concept_synthesis(provider, localization_job, local_candidates, error, &scan_ref));
    std::vector<common_flydelta_concept_candidate> layer_family;
    for (const auto & candidate : local_candidates) {
        if (candidate.kind != common_flydelta_concept_candidate_kind::raw_mean ||
                candidate.synthesis_semantics != common_flydelta_concept_synthesis_semantics::control_residualized) continue;
        layer_family.push_back(candidate);
    }
    CHECK(layer_family.size() == 2 && layer_family[0].values != layer_family[1].values);
    std::string family_ref;
    CHECK(localization_callbacks.persist_experimental_layer_family_for_job(
        localization_job, layer_family, scan_ref, family_ref, error));
    localization_job.seed.candidate_ref = family_ref;
    std::vector<common_flydelta_basis_direction> family_directions;
    uint32_t origin = 0;
    CHECK(daemon_flydelta_resolve_concept_layer_family(provider, localization_job, family_directions, origin, error));
    CHECK(origin == 2 && family_directions.size() == 2);
    std::string family_json;
    CHECK(resources.read_text(family_ref, provider->authority, 1024 * 1024, family_json, error));
    auto corrupted_family = flydelta_json::parse(family_json);
    corrupted_family["directions"][0]["values"] = {0.0f, 1.0f};
    std::string corrupted_ref;
    CHECK(put(corrupted_family, corrupted_ref));
    auto corrupt_job = localization_job;
    corrupt_job.seed.candidate_ref = corrupted_ref;
    CHECK(!daemon_flydelta_resolve_concept_layer_family(provider, corrupt_job, family_directions, origin, error));
    auto wrong_baseline = localization_job;
    wrong_baseline.seed.baseline_ref = "baseline:other";
    CHECK(!daemon_flydelta_resolve_concept_layer_family(provider, wrong_baseline, family_directions, origin, error));
    arm.intervention_ref = family_ref;
    arm.layer_indices = {2};
    CHECK(binding.prepare_arm(arm, request, error));
    const auto first_overlay = request.flydelta_activation->sparse_overlay.data;
    arm.layer_indices = {4};
    CHECK(binding.prepare_arm(arm, request, error));
    CHECK(first_overlay != request.flydelta_activation->sparse_overlay.data);
    arm.layer_indices = {3};
    CHECK(!binding.prepare_arm(arm, request, error));
    // Model-free positive-only host seam: authorized input -> capture resource
    // -> persisted material -> synthesis -> ordinary direction artifact.
    // The synthetic capture has no verifier result or behavioral outcome.
    std::vector<std::string> positive_relations;
    for (size_t i = 0; i < 3; ++i) {
        std::string context_ref;
        CHECK(put(flydelta_json{{"prompt", "Independent positive concept example " + std::to_string(i)}}, context_ref));
        common_flydelta_teaching_relation input;
        input.schema_version = 2; input.positive_only = true;
        input.id = "positive-relation:" + std::to_string(i);
        input.teaching_key = "concept:positive"; input.behavior_key = "behavior:seams";
        input.source = common_adaptation_evidence_source::user_taught_concept;
        input.scope = job_scope; input.task_fingerprint = "positive-task:" + std::to_string(i);
        input.conditioned_ref = context_ref;
        input.conditioned_origin = common_flydelta_teaching_origin::user_supplied;
        input.verifier_ref = "verifier:experiment"; input.evidence_ref = "evidence:positive";
        input.host_approved = true; input.status = common_flydelta_teaching_relation_status::resolved;
        CHECK(common_flydelta_teaching_relation_validate(input, error));
        if (i == 0) {
            daemon_flydelta_learning_source source;
            source.source_class = "controlled_experiment"; source.producer_split = "evaluation";
            source.family = "family:producer-contract";
            source.verifier = {{"semantic_kind", "dataset_operation"}, {"expected_decision", {{"name", "data.aggregate"}, {"arguments", arguments}}}};
            daemon_flydelta_learning_context context;
            common_chat_msg exact_message;
            exact_message.role = "user"; exact_message.content = "Exact post-presentation context";
            context.generation.messages.push_back(exact_message);
            context.generation.options.n_predict = 64;
            context.verification_tools = schemas;
            source.contexts["conditioned"] = context;
            common_flydelta_teaching_relation recorded;
            CHECK(!daemon_flydelta_persist_learning_source(provider, input, source, recorded, error));
            source.contexts["conditioned"].output_format = common_agent_tool_output_format::compact_dsl;
            source.contexts["conditioned"].presentation_prepared = true;
            CHECK(daemon_flydelta_persist_learning_source(provider, input, source, recorded, error));
            std::string text;
            CHECK(resources.read_text(recorded.id, provider->authority, 1024*1024, text, error));
            const auto payload = flydelta_json::parse(text);
            CHECK(payload.at("learning_source").at("producer_split") == "evaluation");
            CHECK(payload.at("learning_source").at("source_class") == "controlled_experiment");
            CHECK(recorded.verifier_ref != input.verifier_ref && recorded.conditioned_ref != input.conditioned_ref);
            CHECK(daemon_flydelta_parse_context(*provider, recorded.conditioned_ref, request, error, &schemas));
            CHECK(request.tools.empty() && schemas.size() == 1);
            CHECK(request.messages.front().content == "Exact post-presentation context");
            if (const char * output = std::getenv("ALC_NATIVE_SOURCE_EXPORT")) {
                flydelta_json exported = flydelta_json::object();
                for (const auto & reference : {recorded.id, recorded.conditioned_ref, recorded.verifier_ref}) {
                    CHECK(resources.read_text(reference, provider->authority, 4*1024*1024, text, error));
                    exported[reference] = flydelta_json::parse(text);
                }
                std::ofstream stream(output);
                stream << exported.dump(2) << '\n';
                CHECK(stream.good());
            }
            source.contexts["conditioned"].generation.tools = schemas;
            CHECK(!daemon_flydelta_persist_learning_source(provider, input, source, recorded, error));
        }
        common_flydelta_teaching_relation stored;
        CHECK(daemon_flydelta_persist_teaching_relation(&resources, provider->authority, input, stored, error));
        CHECK(provider->teaching_material_runtime->observe_relation(stored, error));
        positive_relations.push_back(stored.id);
    }
    auto positive_group = provider->teaching_material_runtime->store().groups().back();
    CHECK(positive_group.positive_only && positive_group.relation_set_ready);
    auto positive_job = localization_job;
    positive_job.id = "job:positive-only";
    positive_job.teaching_material_group_ref = positive_group.group_ref;
    positive_job.seed.candidate_ref.clear();
    positive_job.concept_localization.layers = {2, 4};
    const auto positive_material_key = common_flydelta_concept_localization_material_key(positive_job);
    for (const int layer : {2, 4}) for (const auto & ref : positive_relations) {
        daemon_flydelta_concept_relation_material material;
        CHECK(daemon_flydelta_parse_teaching_relation(*provider, ref, material, error));
        CHECK(material.relation.positive_only);
        material.relation_resource_ref = ref;
        material.layer_index = layer; material.capture_set_ref = positive_material_key;
        material.capture_identity = material_identity;
        common_flydelta_hidden_state_capture capture;
        capture.captured = true; capture.model_profile_fingerprint = provider->model_profile_fingerprint;
        capture.capture_layout_revision = provider->capture_layout_revision;
        capture.layer_indices = {static_cast<uint32_t>(layer)}; capture.n_embd = 2; capture.token_index = 0;
        capture.position = common_flydelta_capture_position::generation_boundary;
        capture.values = {1.0f, 0.2f};
        common_flydelta_arm_result captured;
        captured.executed = true; captured.capture_ref = "capture:" + ref;
        CHECK(!captured.host_evaluated && !captured.verifier_known);
        std::string positive_ref;
        CHECK(daemon_flydelta_persist_positive_capture(provider, positive_group, material,
            captured, capture, positive_ref, error));
        CHECK(provider->teaching_material_runtime->observe_layer_trajectory(positive_group.group_ref,
            layer, ref, positive_ref, error, positive_material_key));
    }
    common_flydelta_teaching_material_store positive_reloaded;
    CHECK(common_flydelta_teaching_material_store_from_json(
        common_flydelta_teaching_material_store_to_json(provider->teaching_material_runtime->store()),
        positive_reloaded, error));
    provider->teaching_material_runtime->store() = std::move(positive_reloaded);
    local_candidates.clear();
    CHECK(daemon_flydelta_run_concept_synthesis(provider, positive_job, local_candidates, error, &scan_ref));
    CHECK(local_candidates.size() == 2 && local_candidates.front().experimental_only &&
        !local_candidates.front().learning_eligible);
    CHECK(local_candidates.front().synthesis_semantics == common_flydelta_concept_synthesis_semantics::positive_only);
    CHECK(common_flydelta_select_concept_synthesis_frontier(local_candidates, 1) == std::vector<size_t>{0});
    common_flydelta_direction_candidate positive_direction;
    CHECK(common_flydelta_concept_candidate_to_direction(local_candidates.front(), positive_direction, error));
    std::string positive_direction_ref;
    CHECK(localization_callbacks.persist_experimental_direction_for_job(
        positive_job, positive_direction, positive_direction_ref, error));
    std::string positive_artifact;
    CHECK(resources.read_text(positive_direction_ref, provider->authority, 1024 * 1024, positive_artifact, error));
    const auto synthesis = flydelta_json::parse(positive_artifact)["synthesis"];
    CHECK(synthesis["synthesis_semantics"] == "positive_only" && synthesis["sample_count"] == 3 &&
        synthesis["experimental_only"] == true && synthesis["learning_eligible"] == false);

    std::cout << "daemon_seams=passed controlled_backend=yes model_quality_claim=no\n";
}
