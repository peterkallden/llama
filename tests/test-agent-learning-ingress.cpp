#include "tools/agent/runtime/agent-learning-producer.h"
#include "tools/agent/runtime/agent-learning-ingress.h"
#include "tools/agent/runtime/agent-learning-review.h"
#include "agent/interaction.h"
#include "tools/agent/runtime/agent-runtime-resident.h"
#include "plan/plan-in-memory.h"
#include <fstream>
#include <cstdlib>
#include "agent/adaptation/learning-domain-policy.h"
#include "tools/agent/resource/agent-resource-store.h"
#include "agent/contracts/agent-result.h"
#include <iostream>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) { std::cerr << "check failed at " << __LINE__ << '\n'; return 1; } } while (false)
struct model : common_agent_inference {
    size_t calls = 0;
    std::shared_ptr<common_learning_execution_identity> identity = std::make_shared<common_learning_execution_identity>();
    bool generate(const common_agent_generation_request &, common_agent_generation_result & out) override {
        ++calls; out = {}; out.content = "decision"; out.status = common_agent_generation_status::completed;
        out.stop_reason = common_agent_generation_stop_reason::eos; out.execution_identity = identity; return true;
    }
};
struct batch_failure final : model {
    bool generate_batch(const std::vector<common_agent_generation_request> &,
            std::vector<common_agent_generation_result> &) override {
        ++calls; throw std::runtime_error("batch backend failed");
    }
};
struct legacy final : agent_learning_producer {
    size_t generations = 0, executions = 0, completions = 0, bindings = 0;
    void bound_call(const common_agent_tool_call &, const common_agent_tool_call &) override { ++bindings; }
    void completed(const common_plan_state &, const common_agent_result *) override { ++completions; }
    void generation(const common_agent_generation_request &, const common_agent_generation_result &,
        const std::vector<common_chat_tool> &, common_agent_tool_output_format) override { ++generations; }
    void execution(const common_agent_tool_call &, const common_tool_execution_result &) override { ++executions; }
};
struct throwing final : agent_learning_producer {
    void generation(const common_agent_generation_request &, const common_agent_generation_result &,
        const std::vector<common_chat_tool> &, common_agent_tool_output_format) override {}
    void execution(const common_agent_tool_call &, const common_tool_execution_result &) override {}
    void decision(const common_agent_generation_request &, const common_agent_generation_result &,
        const agent_learning_decision_observation &) override { throw std::runtime_error("test failure"); }
};
struct assessor final : model {
    bool keep = true;
    bool generate(const common_agent_generation_request & request, common_agent_generation_result & out) override {
        ++calls;
        const auto input = nlohmann::ordered_json::parse(request.messages.back().content);
        const auto ref = input.at("examples").front().at("source_ref");
        out = {}; out.status = common_agent_generation_status::completed;
        out.stop_reason = common_agent_generation_stop_reason::eos; out.execution_identity = identity;
        out.content = "reviews[0].source_ref: " + ref.dump() + "\nreviews[0].retain: " + (keep ? "true" : "false") +
            "\nreviews[0].confidence: 0.9\nreviews[0].reuse: 0.8\nreviews[0].reason: \"Useful supported substep\"";
        return true;
    }
};
int main() {
    model backend;
    backend.identity->kind = "alc"; backend.identity->model_sha256 = std::string(64, 'a');
    backend.identity->tokenizer_fingerprint = std::string(64, 'b');
    backend.identity->template_fingerprint = std::string(64, 'c');
    backend.identity->execution_context_fingerprint = std::string(64, 'd');
    backend.identity->alc_version = "v00000003"; backend.identity->alc_artifact_sha256 = std::string(64, 'e');
    CHECK(common_learning_execution_known(*backend.identity));
    auto unknown = *backend.identity; unknown.alc_artifact_sha256.clear(); CHECK(!common_learning_execution_known(unknown));
    auto blobs = std::make_shared<agent_in_memory_blob_store>();
    agent_catalogued_resource_store store(blobs, std::make_unique<agent_in_memory_resource_catalog>());
    common_agent_request owner; owner.namespace_id = "test"; owner.session_id = "ingress"; owner.turn_id = "turn";
    owner.prompt = "Compare evidence";
    auto teaching = std::make_shared<legacy>();
    auto producer = make_agent_learning_ingress(&store, owner, teaching, "controlled_experiment");
    auto inference = make_agent_observed_inference(backend, producer);
    common_agent_generation_request request; request.purpose = common_agent_generation_purpose::reflection;
    common_chat_msg message; message.role = "user"; message.content = "Review evidence"; request.messages = {message};
    auto result = inference->generate_result(request);
    CHECK(backend.calls == 1 && producer->ingress_status().observed == 1);
    CHECK(result.execution_identity->alc_version == "v00000003");
    agent_generate_observed(*inference, request, {}, common_agent_tool_output_format::compact_dsl, producer);
    CHECK(backend.calls == 2 && producer->ingress_status().observed == 2 && teaching->generations == 1);
    agent_observe_tool_binding(producer,{"tool","{}"},{"tool",R"({"bound":true})"});
    CHECK(teaching->bindings == 1);
    std::vector<common_agent_generation_result> batch;
    CHECK(inference->generate_batch({request, request}, batch));
    CHECK(backend.calls == 4 && producer->ingress_status().observed == 4);
    producer->decision(request, result, {99, "model", "reflection"});
    producer->decision(request, result, {99, "model", "reflection"});
    CHECK(producer->ingress_status().observed == 5 && producer->ingress_status().duplicate == 1);
    common_plan_state plan; plan.id = "plan"; plan.namespace_id = owner.namespace_id; plan.session_id = owner.session_id;
    common_plan_step step; step.id = "review"; step.objective = "Compare sources"; plan.steps = {step};
    producer->completed(plan);
    CHECK(producer->ingress_status().observed == 6);
    agent_resource_read_authority authority; authority.namespace_id = owner.namespace_id; authority.session_id = owner.session_id;
    std::vector<agent_resource_descriptor> rows; std::string error;
    CHECK(store.list(authority, rows, error) && rows.size() == 6);
    size_t decisions = 0;
    for (const auto & row : rows) {
        std::string text; CHECK(store.read_text(row.uri, authority, 1024*1024, text, error));
        auto value = nlohmann::json::parse(text);
        CHECK(value["source_class"] == "controlled_experiment" && value["status"] == "pending");
        if (row.metadata.purpose == "learning_decision") {
            ++decisions; CHECK(value["execution_identity"]["kind"] == "alc");
            CHECK(value["reference_execution"] == false && value["context"]["messages"][0]["content"] == message.content);
        } else CHECK(value["prediction_status"] == "not_recorded_before_evaluation");
    }
    CHECK(decisions == 5);
    common_agent_result failure; failure.error = "cancelled before completion";
    agent_observe_learning_checkpoint(producer, plan, &failure);
    CHECK(teaching->completions == 1 && producer->ingress_status().observed == 7);
    auto reopened = make_agent_learning_ingress(&store, owner, {}, "controlled_experiment");
    reopened->decision(request, result, {99, "model", "reflection"});
    CHECK(reopened->ingress_status().observed == 0 && reopened->ingress_status().duplicate == 1);
    common_learning_domain_policy denied; denied.configured = true;
    auto excluded = make_agent_learning_ingress(&store, owner, {}, denied, "controlled_experiment");
    auto excluded_inference = make_agent_observed_inference(backend, excluded);
    CHECK(excluded_inference->generate_result(request).content == "decision");
    CHECK(excluded->ingress_status().observed == 0);
    auto failing = make_agent_learning_ingress(nullptr, owner, {});
    auto no_store = make_agent_observed_inference(backend, failing);
    CHECK(no_store->generate_result(request).content == "decision" && failing->ingress_status().dropped == 1);
    auto observer_error = make_agent_observed_inference(backend, std::make_shared<throwing>());
    CHECK(observer_error->generate_result(request).content == "decision");
    batch_failure broken;
    auto failure_producer = make_agent_learning_ingress(&store, owner, {});
    auto broken_inference = make_agent_observed_inference(broken, failure_producer);
    bool rethrown = false;
    try { broken_inference->generate_batch({request, request}, batch); }
    catch (const std::runtime_error & exception) { rethrown = std::string(exception.what()) == "batch backend failed"; }
    CHECK(rethrown && broken.calls == 1 && failure_producer->ingress_status().observed == 2);
    common_learning_review_policy parsed_policy;
    CHECK(common_learning_review_policy_parse({{"mode","ask"},{"stages",{{"reasoning",{{"min_confidence",0.95}}}}}},parsed_policy,error));
    CHECK(parsed_policy.mode == "ask" && parsed_policy.stages.at("reasoning").min_confidence > 0.9f);
    CHECK(!common_learning_review_policy_parse({{"mode","unknown"}},parsed_policy,error));
    CHECK(!common_learning_review_policy_parse({{"min_confidence",1.1}},parsed_policy,error));
    CHECK(!common_learning_review_policy_parse({{"max_candidates",true}},parsed_policy,error));
    error.clear();
    common_agent_runtime_config review_config;
    common_agent_result completed; completed.response = "Completed work";
    assessor reviewer; reviewer.identity = backend.identity;
    CHECK(agent_review_learning(reviewer,owner,review_config,producer,completed,true,error));
    CHECK(reviewer.calls == 0); // Default collection never invokes a reviewer.
    review_config.learning_review.mode = "always_train";
    CHECK(agent_review_learning(reviewer,owner,review_config,producer,completed,true,error));
    CHECK(reviewer.calls == 1 && completed.response == "Completed work");
    CHECK(store.list(authority,rows,error));
    bool approved = false;
    for (const auto & row : rows) if (row.metadata.purpose == "learning_admission") {
        std::string text; CHECK(store.read_text(row.uri,authority,1024*1024,text,error));
        const auto value = nlohmann::json::parse(text);
        approved = value.at("permission").at("state") == "approved";
        CHECK(value.at("semantic_verification") == "model_assessed");
        CHECK(value.at("objective") == "reference_imitation");
    }
    CHECK(approved);
    // Large replay-only grammars must not consume the review prompt budget.
    auto budget_owner = owner; budget_owner.turn_id = "review-budget";
    auto budget_producer = make_agent_learning_ingress(&store,budget_owner,{});
    auto budget_request = request;
    budget_request.grammar = std::string(70000, 'g');
    budget_producer->decision(budget_request,result,{1,"model","reflection"});
    auto budget_config = review_config;
    budget_config.learning_review.max_context_chars = 2048;
    const auto calls_before_budget = reviewer.calls;
    CHECK(agent_review_learning(reviewer,budget_owner,budget_config,budget_producer,completed,true,error));
    CHECK(reviewer.calls == calls_before_budget + 1);
    // Actual messages, candidate output and host checks still enforce the bound.
    budget_request.messages.front().content = std::string(4096, 'x');
    auto oversized_owner = owner; oversized_owner.turn_id = "review-oversized";
    auto oversized_producer = make_agent_learning_ingress(&store,oversized_owner,{});
    oversized_producer->decision(budget_request,result,{1,"model","reflection"});
    CHECK(agent_review_learning(reviewer,oversized_owner,budget_config,oversized_producer,completed,true,error));
    CHECK(reviewer.calls == calls_before_budget + 1);
    auto oversized_output_owner = owner; oversized_output_owner.turn_id = "review-oversized-output";
    auto oversized_output_producer = make_agent_learning_ingress(&store,oversized_output_owner,{});
    auto large_output = result; large_output.content = std::string(4096, 'o');
    oversized_output_producer->decision(request,large_output,{1,"model","reflection"});
    CHECK(agent_review_learning(reviewer,oversized_output_owner,budget_config,oversized_output_producer,completed,true,error));
    CHECK(reviewer.calls == calls_before_budget + 1);
    auto large_host = completed; large_host.error = std::string(4096, 'e');
    CHECK(agent_review_learning(reviewer,budget_owner,budget_config,budget_producer,large_host,false,error) == false);
    CHECK(reviewer.calls == calls_before_budget + 1);
    review_config.learning_review.mode = "ask";
    auto asking = owner; asking.interaction = std::make_shared<common_agent_interaction_state>();
    CHECK(agent_review_learning(reviewer,asking,review_config,producer,completed,true,error));
    CHECK(completed.input_required && asking.interaction->pending());
    const auto pending = asking.interaction->pending();
    const auto key = pending->requests.begin().key();
    CHECK(asking.interaction->apply(pending->revision,{{key,{{"action","accept"},{"content",{{"train",true}}}}}},error));
    CHECK(asking.interaction->continuation()->stage == common_agent_interaction_stage::learning_review);
    common_plan_in_memory_store input_plans;
    common_agent_runtime_execution_control control; control.interaction = asking.interaction;
    std::string input_plan;
    CHECK(resolve_agent_runtime_input_plan(input_plans,control,asking.turn_id,input_plan,error));
    CHECK(input_plan.empty());
    const auto before_resume = reviewer.calls;
    const auto resumed = agent_resume_learning_review(asking,completed,error);
    CHECK(resumed && *resumed && completed.response == "Completed work");
    CHECK(agent_review_learning(reviewer,asking,review_config,producer,completed,*resumed,error));
    CHECK(!completed.input_required && completed.response == "Completed work" && reviewer.calls == before_resume);
    CHECK(agent_review_learning(reviewer,asking,review_config,producer,completed,true,error));
    CHECK(reviewer.calls == before_resume);
    auto rejected = owner; rejected.interaction = std::make_shared<common_agent_interaction_state>();
    reviewer.keep = false;
    CHECK(agent_review_learning(reviewer,rejected,review_config,producer,completed,true,error));
    CHECK(!rejected.interaction->pending() && !completed.input_required);
    reviewer.keep = true;
    auto declining = owner; declining.turn_id = "decline-turn";
    declining.interaction = std::make_shared<common_agent_interaction_state>();
    auto decline_producer = make_agent_learning_ingress(&store,declining,{},"controlled_experiment");
    decline_producer->decision(request,result,{1,"model","reasoning"});
    CHECK(agent_review_learning(reviewer,declining,review_config,decline_producer,completed,true,error));
    const auto decline = declining.interaction->pending(); CHECK(decline);
    CHECK(declining.interaction->apply(decline->revision,{{decline->requests.begin().key(),{{"action","accept"},{"content",{{"train",false}}}}}},error));
    CHECK(agent_resume_learning_review(declining,completed,error));
    CHECK(agent_review_learning(reviewer,declining,review_config,decline_producer,completed,true,error));
    CHECK(!completed.input_required && completed.response == "Completed work");
    auto partial_owner = owner; partial_owner.turn_id = "partial-turn";
    partial_owner.interaction = std::make_shared<common_agent_interaction_state>();
    auto partial_producer = make_agent_learning_ingress(&store,partial_owner,{},"controlled_experiment");
    partial_producer->decision(request,result,{1,"model","reasoning"});
    common_agent_result partial; partial.response = "Useful partial result"; partial.error = "Later phase failed";
    std::string partial_error = partial.error;
    CHECK(agent_review_learning(reviewer,partial_owner,review_config,partial_producer,partial,false,partial_error));
    CHECK(partial.input_required && partial.response == "Useful partial result");
    const auto question = partial_owner.interaction->pending(); CHECK(question);
    CHECK(partial_owner.interaction->apply(question->revision,{{question->requests.begin().key(),
        {{"action","accept"},{"content",{{"train",true}}}}}},error));
    const auto partial_resume = agent_resume_learning_review(partial_owner,partial,partial_error);
    CHECK(partial_resume.has_value() && !*partial_resume);
    CHECK(!agent_review_learning(reviewer,partial_owner,review_config,partial_producer,partial,*partial_resume,partial_error));
    CHECK(!partial.input_required && partial_error == "Later phase failed" && partial.response == "Useful partial result");
    if (const char * path = std::getenv("ALC_NATIVE_ADMISSION_EXPORT")) {
        CHECK(store.list(authority,rows,error));
        nlohmann::ordered_json exported = nlohmann::ordered_json::object();
        for (const auto & row : rows) {
            std::string text; CHECK(store.read_text(row.uri,authority,1024*1024,text,error));
            exported[row.uri] = nlohmann::ordered_json::parse(text);
        }
        std::ofstream(path) << exported.dump();
    }
    return 0;
}
