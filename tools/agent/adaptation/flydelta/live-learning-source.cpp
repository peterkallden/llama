#include "learning-source.h"
#include "../../daemon/agent-daemon-flydelta-internal.h"
#include "tools/agent/runtime/agent-runtime-tooling.h"
#include <mutex>
#include "agent/grounding/workflow-learning-contract.h"
#include "plan/plan-context.h"
#include "plan/plan-workflow-state.h"

namespace agent_daemon_flydelta_internal {
namespace {
struct observed_generation {
    daemon_flydelta_learning_context context;
    common_agent_generation_result generated;
    common_agent_tool_call call;
    json document;
    json decision_binding;
};

bool same_call(const common_agent_tool_call & a, const common_agent_tool_call & b) {
    if (a.name != b.name) return false;
    const auto left = nlohmann::json::parse(a.arguments_json, nullptr, false);
    const auto right = nlohmann::json::parse(b.arguments_json, nullptr, false);
    return !left.is_discarded() && !right.is_discarded() && left == right;
}

class live_learning_producer final : public agent_learning_producer {
public:
    live_learning_producer(std::shared_ptr<daemon_flydelta_resource_provider> provider,
            common_agent_request request, agent_learning_behavior_verifier verifier,
            common_learning_domain_policy policy, std::map<std::string,std::string> families, std::string source_class)
        : provider(std::move(provider)), request(std::move(request)), verifier(std::move(verifier)),
          policy(std::move(policy)), families(std::move(families)), source_class(std::move(source_class)) {}

    void generation(const common_agent_generation_request & input, const common_agent_generation_result & output,
            const std::vector<common_chat_tool> & tools, common_agent_tool_output_format format) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (events >= 32 || tools.empty() || !common_agent_generation_succeeded(output) ||
                output.stop_reason != common_agent_generation_stop_reason::eos || output.content.size() > 1024U*1024U) return;
        observed_generation value;
        value.context.generation = input; value.context.output_format = format;
        value.context.presentation_prepared = true; value.context.verification_tools = tools;
        std::string error;
        if (!daemon_flydelta_learning_context_json(value.context, value.document, error) ||
                !common_parse_model_tool_call(format, output.content, tools, value.call, error)) return;
        const auto size = value.document.dump().size() + output.content.size();
        if (size > 8U*1024U*1024U) return;
        // A bounded queue links asynchronous completions to the exact generated call.
        if (generations.size() >= 8 || buffered_bytes + size > 8U*1024U*1024U) { generations.clear(); buffered_bytes = 0; }
        value.generated.execution_identity = output.execution_identity;
        value.generated.content = output.content; value.generated.decoded_tokens = output.decoded_tokens;
        value.generated.status = output.status; value.generated.stop_reason = output.stop_reason;
        generations.push_back(std::move(value)); buffered_bytes += size;
    }

    void bound_call(const common_agent_tool_call & model_call, const common_agent_tool_call & execution_call) override {
        if (model_call.name != execution_call.name ||
                model_call.arguments_json.size() + execution_call.arguments_json.size() > 65536) return;
        const auto model_arguments = json::parse(model_call.arguments_json, nullptr, false);
        const auto execution_arguments = json::parse(execution_call.arguments_json, nullptr, false);
        if (!model_arguments.is_object() || !execution_arguments.is_object()) return;
        const json binding{{"schema","host-tool-decision-binding.v1"},
            {"model_call",{{"name",model_call.name},{"arguments",model_arguments}}},
            {"execution_call",{{"name",execution_call.name},{"arguments",execution_arguments}}}};
        const auto bytes = binding.dump().size();
        std::lock_guard<std::mutex> lock(mutex);
        if (bytes > 65536 || buffered_bytes + bytes > 8U*1024U*1024U) return;
        const auto found = std::find_if(generations.rbegin(), generations.rend(), [&](const auto & value) {
            return value.decision_binding.is_null() && same_call(value.call, model_call);
        });
        if (found == generations.rend()) return;
        found->decision_binding = binding;
        found->call = execution_call;
        buffered_bytes += bytes;
    }

    void execution(const common_agent_tool_call & call, const common_tool_execution_result & result) override {
        std::unique_lock<std::mutex> lock(mutex);
        if (events >= 32 || !allowed(call.name)) return;
        const auto matches = [&](const auto & g) {
            if (same_call(g.call, call)) return true;
            // Later workflow materialization may add host-owned arguments.
            // Only an explicitly bound decision may follow those additions;
            // every already-bound field must retain its exact value.
            if (g.decision_binding.is_null() || g.call.name != call.name) return false;
            const auto prior = nlohmann::json::parse(g.call.arguments_json, nullptr, false);
            const auto actual = nlohmann::json::parse(call.arguments_json, nullptr, false);
            if (!prior.is_object() || !actual.is_object()) return false;
            for (auto it = prior.begin(); it != prior.end(); ++it)
                if (!actual.contains(it.key()) || actual.at(it.key()) != it.value()) return false;
            return true;
        };
        const auto found = std::find_if(generations.rbegin(), generations.rend(), matches);
        if (found == generations.rend()) return;
        if (std::count_if(generations.begin(), generations.end(), matches) != 1) {
            generations.erase(std::remove_if(generations.begin(), generations.end(), matches), generations.end());
            buffered_bytes = 0;
            for (const auto & g : generations) buffered_bytes += g.document.dump().size() + g.generated.content.size() + (g.decision_binding.is_null() ? 0 : g.decision_binding.dump().size());
            return;
        }
        auto value = *found;
        if (!same_call(value.call, call)) {
            value.decision_binding["execution_call"] = {{"name",call.name},
                {"arguments",json::parse(call.arguments_json)}};
            if (value.decision_binding.dump().size() > 65536) return;
            value.call = call;
        }
        generations.erase(std::next(found).base());
        buffered_bytes = 0;
        for (const auto & g : generations) buffered_bytes += g.document.dump().size() + g.generated.content.size() + (g.decision_binding.is_null() ? 0 : g.decision_binding.dump().size());
        agent_learning_verification proof;
        lock.unlock();
        if (result.ok && verifier) proof = verifier(request, value.context.generation, value.generated, call, result);
        lock.lock();
        if (events >= 32) return;
        auto spec = proof.verifier_json.empty() ? json() : json::parse(proof.verifier_json, nullptr, false);
        const bool known = proof.host_verified && spec.is_object() && !spec.empty() &&
            !proof.evidence_ref.empty() && !proof.task_key.empty() && !proof.family.empty();
        const bool passed = result.ok && known && proof.passed;
        if (known && !value.decision_binding.is_null()) spec["decision_binding"] = value.decision_binding;
        if (result.ok && !known && result.output.size() <= 65536) {
            const size_t size = value.document.dump().size() + value.generated.content.size() + result.output.size() +
                (value.decision_binding.is_null() ? 0 : value.decision_binding.dump().size());
            if (workflow_pending.size() >= 8 || pending_bytes + size > 8U*1024U*1024U) {
                workflow_pending.clear(); pending_bytes = 0;
            }
            if (size <= 8U*1024U*1024U) {
                workflow_pending.push_back({value, result.output}); pending_bytes += size;
            }
        }
        const auto previous = failed.find(call.name);
        if (result.ok && !passed && previous == failed.end() && !(known && !proof.passed)) return; // Normal success alone is not a teaching demonstration.
        const auto text = task_text();
        const std::string task = proof.task_key.empty() ? "observed-task:" +
            hash_sha256_hex(text.data(), text.size()) : proof.task_key;
        json metadata{{"schema","flydelta-learning-source.v1"},{"source_class",source_class == "controlled_experiment" ? source_class : known ? proof.source_class : "unknown"},
            {"producer_split",known ? proof.producer_split : "unassigned"},
            {"family",proof.family.empty() ? "tool:" + call.name : proof.family},{"task_key",task}};
        if (!valid_metadata(metadata)) return;
        std::string error, context_ref;
        if (!put(value.document, "flydelta_learning_context", context_ref, error)) return;
        json event{{"kind","flydelta_observed_recovery"},{"schema_version",1},{"task_fingerprint",task},
            {"conditioned_ref",context_ref},{"host_approved",false},{"status","observed"},
            {"learning_source",metadata},{"tool",call.name},{"tool_execution_ok",result.ok},
            {"failure_code",result.failure_code},{"failure_class",common_tool_failure_class_name(result.failure_class)},
            {"observed_response",value.generated.content},
            {"verification_status",passed ? "host_verified" : known ? "host_rejected" : "missing_host_verifier"},
            {"event_kind",!result.ok || (known && !proof.passed) ? "observed_failure" : previous != failed.end() ? "observed_recovery" : "positive_demonstration"}};
        event["execution_evidence_refs"] = json::array();
        for (const auto & reference : result.resource_refs) event["execution_evidence_refs"].push_back(reference.uri);
        if (previous != failed.end()) { event["failed_context_ref"] = previous->second.context; event["failed_event_ref"] = previous->second.event; }
        if (known) {
            event["evidence_ref"] = proof.evidence_ref; event["verified_passed"] = proof.passed;
            std::string verifier_ref;
            if (!put(spec,"flydelta_learning_verifier",verifier_ref,error)) return;
            event["verifier_ref"] = verifier_ref;
        }
        if (passed) {
            event["kind"] = "flydelta_verified_execution"; event["host_approved"] = true; event["status"] = "resolved";
            event["positive_only"] = true; event["evidence_ref"] = proof.evidence_ref;
        }
        // A global material index is not evidence of this generation's model.
        // Background qualification binds the actual frozen reference execution.
        if (!value.decision_binding.is_null()) event["decision_binding"] = value.decision_binding;
        event["source_execution"] = common_learning_execution_json(value.generated.execution_identity ?
            *value.generated.execution_identity : common_learning_execution_identity{});
        event["source_model_identity_status"] = value.generated.execution_identity &&
            common_learning_execution_known(*value.generated.execution_identity) ? "observed" : "not_available_at_turn_seam";
        std::string event_ref;
        if (!put(event, passed ? "flydelta_verified_execution" : "flydelta_observed_recovery", event_ref, error)) return;
        ++events;
        if (!result.ok || (known && !proof.passed)) failed[call.name] = {context_ref,event_ref};
        else if (previous != failed.end()) failed.erase(previous);
    }

    void answer_generation(const common_agent_generation_request & input,
            const common_agent_generation_result & output,const json & handles) override {
        std::lock_guard<std::mutex> lock(mutex);
        if(events>=32 || !common_agent_generation_succeeded(output) || output.stop_reason!=common_agent_generation_stop_reason::eos ||
                output.content.size()>1024U*1024U || !handles.is_array() || handles.empty() || handles.dump().size()>8192)return;
        if(policy.configured)for(const auto & handle:handles) {
            if(handle.value("operation","").empty() || !allowed(handle.at("operation")))return;
        }
        observed_generation value;value.context.generation=input;value.context.output_format=common_agent_tool_output_format::compact_dsl;
        value.context.presentation_prepared=true;value.context.grounded_answer=true;
        std::string error;if(!daemon_flydelta_learning_context_json(value.context,value.document,error))return;
        const auto size=value.document.dump().size()+output.content.size()+handles.dump().size();
        if(size>4U*1024U*1024U)return;
        if(answers.size()>=4 || answer_bytes+size>4U*1024U*1024U){answers.clear();answer_bytes=0;}
        value.generated.execution_identity=output.execution_identity;
        value.generated.content=output.content;value.generated.status=output.status;value.generated.stop_reason=output.stop_reason;
        answers.push_back({std::move(value),handles});answer_bytes+=size;
    }

    void completed(const common_plan_state & plan,const common_agent_result * result=nullptr) override {
        std::unique_lock<std::mutex> lock(mutex);
        if (!plan.workflow_definition || plan.workflow_definition->workflow_ref.empty() ||
                plan.workflow_definition->workflow_revision.empty() || plan.namespace_id != request.namespace_id ||
                plan.session_id != request.session_id || plan.project_id != request.project_id ||
                request.turn_id.empty() || plan.turn_id != request.turn_id) return;
        for (const auto & pending : workflow_pending) {
            if (events >= 32) break;
            const auto & value = pending.generation;
            if (!allowed(value.call.name)) continue;
            const auto matches = [&](const common_plan_step & step) {
                return step.tool_call && same_call(value.call, {step.tool_call->name, step.tool_call->arguments_json});
            };
            if (std::count_if(plan.steps.begin(), plan.steps.end(), matches) != 1 ||
                    std::count_if(workflow_pending.begin(), workflow_pending.end(), [&](const auto & other) {
                        return same_call(value.call, other.generation.call);
                    }) != 1) continue;
            const auto & step = *std::find_if(plan.steps.begin(), plan.steps.end(), matches);
            if (step.status != common_plan_step_status::completed) continue;
            const auto observed = std::find_if(plan.observations.rbegin(), plan.observations.rend(), [&](const auto & observation) {
                const auto * owner = common_plan_find_tool_observation_step(plan, observation);
                return owner && owner->id == step.id && observation.source == value.call.name &&
                    common_plan_workflow_observation_is_usable(observation) && observation.summary == pending.output;
            });
            if (observed == plan.observations.rend()) continue;
            json before_replay,after_replay;
            const auto before=common_agent_collect_workflow_learning_checks(request,plan,common_plan_verification_phase::before_tool,
                step.id,step.tool_call->arguments_json,"{}",before_replay,value.call.name);
            const auto after=common_agent_collect_workflow_learning_checks(request,plan,common_plan_verification_phase::after_tool,
                step.id,step.tool_call->arguments_json,pending.output,after_replay,value.call.name);
            if(!before.passed || !after.passed || !proved(plan,step.id,before) || !proved(plan,step.id,after))continue;
            json checks=before_replay;for(const auto & replay:after_replay)checks.push_back(replay);
            size_t required=0;
            for(const auto * checked:{&before,&after})for(const auto & record:checked->records)
                if(record.value("required",false) && record.value("check","")!="analysis-result-contract")++required;
            if(checks.size()!=required)continue; // Missing/oversized snapshots never weaken the contract.
            json spec;std::string scope;
            if(plan.workflow_definition->result_contracts.count(value.call.name)) {
                const auto requirement=json::parse(step.tool_call->result_requirement_json,nullptr,false);
                spec={{"schema","alc-workflow-result-contract.v1"},{"semantic_kind","workflow_result_requirement"},
                    {"step_id",step.id},{"tool",value.call.name},{"requirement",requirement},
                    {"executed_call",{{"name",value.call.name},{"arguments",json::parse(value.call.arguments_json)}}}};
                common_agent_grounding_result checked;
                if(!common_agent_verify_learning_result_decision(spec,value.call,checked) || !checked.passed)continue;
                scope="workflow_result_requirement";
            } else if(checks.empty())continue;
            if(!checks.empty()) {
                json generic{{"schema","alc-workflow-check-contract.v1"},{"semantic_kind","workflow_checks"},
                    {"tool",value.call.name},{"executed_call",{{"name",value.call.name},{"arguments",json::parse(value.call.arguments_json)}}},
                    {"result",json::parse(pending.output)},{"checks",checks},
                    {"workflow_ref",plan.workflow_definition->workflow_ref},{"workflow_revision",plan.workflow_definition->workflow_revision}};
                if(!spec.is_null())generic["base_contract"]=spec;
                spec=std::move(generic);scope="declared_workflow_checks";
                common_agent_grounding_result checked;
                if(!common_agent_verify_learning_workflow_checks(spec,value.call,checked) || !checked.passed)continue;
            }
            emit_positive(value,spec,plan.workflow_definition->workflow_ref,scope,observed->id,plan.id,step.id);
        }
        workflow_pending.clear();pending_bytes=0;
        if(result && !result->response.empty() && common_agent_workflow_requires_claims(plan)) {
            const auto current_handles=common_agent_workflow_claim_handles(request,plan);
            size_t accepted=0;const answer_snapshot * chosen=nullptr;json chosen_spec;
            for(const auto & pending:answers) {
                if(pending.handles!=current_handles)continue;
                std::string answer,error;json claims;
                if(!common_agent_parse_grounded_draft(pending.generation.generated.content,false,answer,claims,error) || (answer!=result->response &&
                        common_agent_attach_grounded_evidence(pending.generation.generated.content,pending.handles)!=result->response))continue;
                json required=json::array();for(const auto & claim:claims)required.push_back(claim.at("handle"));
                json spec{{"schema","alc-grounded-claims-contract.v1"},{"semantic_kind","grounded_answer"},
                    {"handles",pending.handles},{"required_handles",required},
                    {"workflow_ref",plan.workflow_definition->workflow_ref},{"workflow_revision",plan.workflow_definition->workflow_revision}};
                common_agent_grounding_result checked;bool parsed=false;
                if(!common_agent_verify_learning_grounded_answer(spec,pending.generation.generated.content,checked,parsed) || !parsed || !checked.passed)continue;
                const auto proof=std::find_if(plan.observations.rbegin(),plan.observations.rend(),[](const auto & observation){
                    if(observation.source!="workflow_verification")return false;
                    const auto record=json::parse(observation.summary,nullptr,false);
                    return record.is_object() && record.value("kind","")=="declared_numeric_claims" && record.value("step_id","")=="answer";
                });
                if(proof==plan.observations.rend())continue;
                const auto proof_value=json::parse(proof->summary);
                if(!common_plan_workflow_observation_is_usable(*proof) || proof_value.value("status","")!="passed" || proof_value.at("claims")!=checked.records)continue;
                json replay;
                const auto final_checks=common_agent_collect_workflow_learning_checks(request,plan,common_plan_verification_phase::before_answer,
                    "answer","{}",json{{"answer",answer},{"claims",claims},{"verified_claims",checked.records}}.dump(),replay);
                if(!final_checks.passed || !proved(plan,"answer",final_checks))continue;
                size_t expected=0;for(const auto & record:final_checks.records)
                    if(record.value("required",false) && record.value("check","")!="analysis-result-contract")++expected;
                if(replay.size()!=expected)continue;
                spec["checks"]=replay;chosen=&pending;chosen_spec=spec;++accepted;
            }
            if(accepted==1 && chosen && events<32)emit_positive(chosen->generation,chosen_spec,
                plan.workflow_definition->workflow_ref,"declared_source_claims",plan.id+"#answer",plan.id,"answer");
        }
        answers.clear();answer_bytes=0;
    }

private:
    bool proved(const common_plan_state & plan,const std::string & step,const common_agent_grounding_result & checked) const {
        for(const auto & check:checked.records) {
            if(!check.value("required",false))continue;
            const auto found=std::find_if(plan.observations.rbegin(),plan.observations.rend(),[&](const auto & observation){
                if(observation.source!="workflow_verification")return false;
                const auto record=json::parse(observation.summary,nullptr,false);
                return record.is_object() && record.value("step_id","")==step &&
                    record.value("check","")==check.value("check","") && record.value("phase","")==check.value("phase","");
            });
            if(found==plan.observations.rend() || !common_plan_workflow_observation_is_usable(*found))return false;
            const auto record=json::parse(found->summary);
            if(record.value("status","")!="passed" || record.value("workflow_revision","")!=plan.workflow_definition->workflow_revision ||
                    record.value("input_fingerprint",json{})!=check.at("input_fingerprint"))return false;
            if(check.contains("requirement_fingerprint") && record.value("requirement_fingerprint",json{})!=check.at("requirement_fingerprint"))return false;
        }
        return true;
    }
    void emit_positive(const observed_generation & value,const json & spec,const std::string & family,
            const std::string & scope,const std::string & evidence,const std::string & plan,const std::string & step) {
        if(spec.dump().size()>256*1024)return;
        const auto identity=task_text(); // All views of the same original task share partition identity.
        const json metadata{{"schema","flydelta-learning-source.v1"},{"source_class",source_class},
            {"producer_split","unassigned"},{"family",family},{"task_key","workflow-task:"+hash_sha256_hex(identity.data(),identity.size())}};
        if(!valid_metadata(metadata))return;
        std::string error,context_ref,verifier_ref,event_ref;
        auto bound_spec = spec;
        if (!value.decision_binding.is_null()) bound_spec["decision_binding"] = value.decision_binding;
        if(!put(value.document,"flydelta_learning_context",context_ref,error) || !put(bound_spec,"flydelta_learning_verifier",verifier_ref,error))return;
        json event{{"kind","flydelta_verified_execution"},{"schema_version",1},{"host_approved",true},{"status","resolved"},
            {"positive_only",true},{"conditioned_ref",context_ref},{"verifier_ref",verifier_ref},{"evidence_ref",evidence},
            {"learning_source",metadata},{"task_fingerprint",metadata.at("task_key")},{"tool",value.call.name},
            {"event_kind",scope=="declared_source_claims"?"positive_answer":"positive_demonstration"},{"verification_status","host_verified"},
            {"verification_scope",scope},{"intent_origin",scope=="workflow_result_requirement"?"model_task_interpretation":"host_declared_contract"},
            {"source_model_identity_status","not_available_at_turn_seam"},{"observed_response",value.generated.content},
            {"plan_ref",plan},{"step_id",step}};
        if (!value.decision_binding.is_null()) event["decision_binding"] = value.decision_binding;
        event["source_execution"] = common_learning_execution_json(value.generated.execution_identity ?
            *value.generated.execution_identity : common_learning_execution_identity{});
        if (value.generated.execution_identity && common_learning_execution_known(*value.generated.execution_identity))
            event["source_model_identity_status"] = "observed";
        if(put(event,"flydelta_verified_execution",event_ref,error))++events;
    }
    std::string task_text() const {
        return request.prompt + "\n" + common_chat_msgs_to_json_oaicompat(request.messages).dump();
    }
    bool allowed(const std::string & tool) const {
        if (!policy.configured) return true;
        const auto family = families.find(tool);
        if (family != families.end()) {
            const auto override = policy.tool_use_families.find(family->second);
            if (override != policy.tool_use_families.end()) return override->second;
        }
        return policy.tool_use;
    }
    bool valid_metadata(const json & value) const {
        const std::set<std::string> classes{"unknown","controlled_experiment","natural_observation"};
        const std::set<std::string> splits{"unassigned","discovery","train","calibration","evaluation","retention"};
        return classes.count(value["source_class"].get<std::string>()) && splits.count(value["producer_split"].get<std::string>()) &&
            value["task_key"].get<std::string>().size() <= 512 && value["family"].get<std::string>().size() <= 512;
    }
    bool put(const json & value, const std::string & purpose, std::string & reference, std::string & error) {
        const auto text = value.dump();
        if (text.size() > 4U*1024U*1024U || persisted_bytes + text.size() > 16U*1024U*1024U) return false;
        if (!daemon_flydelta_put_json_resource(provider,"live-learning-" + hash_sha256_hex(text.data(),text.size()).substr(0,24) + ".json",
                purpose,{},text,reference,error)) return false;
        persisted_bytes += text.size(); return true;
    }
    std::shared_ptr<daemon_flydelta_resource_provider> provider;
    common_agent_request request;
    agent_learning_behavior_verifier verifier;
    common_learning_domain_policy policy;
    struct failure_reference { std::string context, event; };
    std::map<std::string,std::string> families;
    std::map<std::string,failure_reference> failed;
    std::vector<observed_generation> generations;
    struct workflow_execution { observed_generation generation; std::string output; };
    std::vector<workflow_execution> workflow_pending;
    struct answer_snapshot { observed_generation generation; json handles; };
    std::vector<answer_snapshot> answers;
    size_t answer_bytes=0;
    std::string source_class;
    size_t pending_bytes = 0;
    size_t events = 0, buffered_bytes = 0, persisted_bytes = 0;
    std::mutex mutex;
};
} // namespace

agent_learning_producer_factory daemon_flydelta_live_learning_factory(agent_resource_store * resources,
        agent_learning_behavior_verifier verifier, std::shared_ptr<common_flydelta_teaching_material_runtime> material,
        common_learning_domain_policy policy, std::string source_class) {
    return [resources,verifier,material,policy,source_class](const common_agent_request & request, const common_agent_runtime_tooling & tooling) {
        auto provider = std::make_shared<daemon_flydelta_resource_provider>();
        provider->resources = resources; provider->teaching_material_runtime = material;
        provider->authority.namespace_id = request.namespace_id; provider->authority.session_id = request.session_id;
        provider->authority.project_id = request.project_id; provider->authority.turn_id = request.turn_id;
        std::map<std::string,std::string> families;
        if (tooling.tool_view) for (const auto & tool : tooling.tools) families[tool.name] = tooling.tool_view->learning_metadata(tool.name).tool_family;
        auto evidence_request=request; evidence_request.grounding_dataset_reader=tooling.grounding_dataset_reader;
        return std::make_shared<live_learning_producer>(provider,evidence_request,verifier,policy,families,source_class);
    };
}
} // namespace agent_daemon_flydelta_internal
