#pragma once
#include "agent/agent-runtime.h"
#include "agent/method-phases.h"
#include "plan/plan-in-memory.h"
#include <algorithm>
#include <stdexcept>

namespace method_phase_scenario {
using json=nlohmann::ordered_json;
static void require(bool ok,const std::string & message) { if(!ok) throw std::runtime_error(message); }

class phase_planner final:public common_planner {
public:
    size_t calls=0;
    bool connected_chain=false;
    bool reject_first_continuation=false;
    bool reject_all_continuations=false;
    bool fail_continuation_transport=false;
    common_plan_proposal create_plan(const common_agent_request & request,std::string & error) override {
        error.clear();++calls;
        if(calls==1 && request.blueprint_definition) require(request.prompt.find("Include dependent work across later phases")!=std::string::npos,
            "initial planner is still restricted to one phase");
        if(calls>1) require(request.prompt.find("method-phase-context.v1")!=std::string::npos,
            "continuation planner lost retained method progress");
        if ((reject_first_continuation || reject_all_continuations) && calls==3) require(request.prompt.find("Host rejected the previous continuation")!=std::string::npos &&
            request.prompt.find("unknown argument binding")!=std::string::npos,
            "continuation retry lost the specific host validation error");
        common_plan_proposal proposal;
        if (fail_continuation_transport && calls>1) {
            error="synthetic planner transport failure";
            proposal.generation=common_agent_generated_text_result{};return proposal;
        }
        if(calls>1) {
            require(request.prompt.find("handle records the entry point")!=std::string::npos,
                "continuation planner is still restricted to one phase");
            require(request.prompt.find("\"progress\"")!=std::string::npos,
                "continuation lost retained phase reuse instructions");
            require(request.prompt.find("Observation blueprint-outline:")==std::string::npos &&
                request.prompt.find("Observation method-review:")==std::string::npos &&
                request.prompt.find("Observation response_review:")==std::string::npos,
                "continuation mixed current method state with historical control observations");
            require(request.method_phase_choices.size()==1,"planner did not receive the dependency-ready phase frontier");
            proposal.selected_method_phase=request.method_phase_choices.front().second;
        }
        proposal.plan.id="method-test";proposal.plan.status=common_plan_status::active;
        proposal.plan.goal="Inspect local code and applicable primary documentation";
        common_plan_step step{"lookup","Inspect evidence","Read the phase's authorized source"};
        step.status=common_plan_step_status::active;
        step.tool_call=common_plan_tool_call{calls==1?"repository.read":"web.fetch","{}"};
        if ((reject_first_continuation && calls==2) || (reject_all_continuations && calls>1))
            step.tool_call->arguments_json=R"({"url":{"$from_step":"invented","$json_pointer":"/url"}})";
        step.selected_tool=step.tool_call->name;
        if(calls>1) step.semantic_alias="source-choice";
        proposal.plan.steps={step};proposal.plan.active_step_id=step.id;
        if(connected_chain && calls==1) {
            auto dependent=step;dependent.id="dependent";dependent.status=common_plan_step_status::pending;
            dependent.depends_on={step.id};dependent.selected_tool="web.fetch";
            dependent.tool_call=common_plan_tool_call{"web.fetch",R"({"context":{"$from_step":"lookup","$json_pointer":"/content"}})"};
            proposal.plan.steps.push_back(dependent);
        }
        return proposal;
    }
};
class phase_executor final:public common_action_executor {
public:
    size_t drafts=0;
    std::string generate_draft(const common_agent_request &,const common_plan_state &,
        const std::vector<std::string> &,std::string & error) override {error.clear();++drafts;return "Inspected evidence and stated limits.";}
};
class phase_tools final:public common_agent_tool_runtime {
public:
    mutable std::vector<std::string> executed;
    bool is_read_only(const std::string &) const override {return true;}
    bool is_policy_gated(const std::string &) const override {return false;}
    bool validate(const common_agent_tool_call & call,std::string & error) const override {
        error.clear();return call.name=="repository.read" || call.name=="web.fetch";
    }
    common_tool_execution_result execute(const common_agent_tool_call & call) const override {
        executed.push_back(call.name);return common_tool_execution_result::success(R"({"content":"verified host source"})");
    }
};
enum class work_closure { accept, revision_tag, legacy_accept };
class phase_reviewer final:public common_reflection_engine {
public:
    bool close_all_after_local=false;
    work_closure closure=work_closure::accept;
    size_t work_reviews=0;
    size_t answer_reviews=0;
    common_reflection_result evaluate(const common_agent_request & request,const common_plan_state & plan,
            const std::string & draft,std::string & error) override {
        const bool intermediate=request.reflection_method_work_review;
        require(intermediate == (draft.find("Intermediate method work review")!=std::string::npos),
            "host review scope disagrees with method-work draft deferral");
        if(intermediate) ++work_reviews; else ++answer_reviews;
        error.clear();common_reflection_result result;
        std::string local,external;
        for(const auto & observation:plan.observations) {
            if(observation.source=="repository.read") local=observation.id;
            if(observation.source=="web.fetch") external=observation.id;
        }
        require(!local.empty(),"method review preceded local source execution");
        if(close_all_after_local) {
            result.decision=common_reflection_decision::accept;result.task_outcome="satisfied";
            result.phase_reviews={{plan.id+":orient","satisfied","Local source is sufficient",{local}},
                {plan.id+":knowledge","not_needed","No external knowledge is required",{local}}};
        } else if(external.empty()) {
            result.decision=common_reflection_decision::revise;
            result.next_action=common_agent_reflection_next_action::revise_plan;
            result.task_outcome="remaining";
            common_plan_operation guidance;guidance.kind=common_plan_operation_kind::set_next_action;
            guidance.value="Inspect the applicable primary source";result.proposed_plan_operations.push_back(guidance);
            result.phase_reviews={{plan.id+":orient","satisfied","Local source inspected",{local}},
                {plan.id+":knowledge","remaining","Need primary documentation",{local}}};
        } else {
            result.decision=common_reflection_decision::accept;result.task_outcome="satisfied";
            result.phase_reviews={{plan.id+":knowledge","satisfied","Applicable primary source inspected",{external}}};
        }
        if (request.reflection_method_work_review && closure==work_closure::revision_tag && result.task_outcome=="satisfied") {
            result.decision=common_reflection_decision::revise;
            result.next_action=common_agent_reflection_next_action::revise_plan;
            result.revision_guidance={"The work outcomes are established; generate the final response."};
        }
        if (request.reflection_method_work_review && closure==work_closure::legacy_accept)
            result.task_outcome.clear();
        return result;
    }
};
inline common_plan_state run(bool reject_first_continuation=false,bool reject_all_continuations=false,bool fail_continuation_transport=false,
        size_t execution_limit=12, size_t tool_limit=2, size_t storage_limit=16, bool close_all_after_local=false, bool connected_chain=false,
        work_closure closure=work_closure::accept) {
    std::string error;
    common_plan_policy_config storage; storage.max_steps=storage_limit;
    common_plan_in_memory_store store{common_plan_policy(storage)};require(store.open("",error),error);
    phase_planner planner;phase_executor executor;phase_reviewer reviewer;phase_tools tools;
    reviewer.close_all_after_local=close_all_after_local;
    reviewer.closure=closure;
    planner.connected_chain=connected_chain;
    planner.reject_first_continuation=reject_first_continuation;
    planner.reject_all_continuations=reject_all_continuations;
    planner.fail_continuation_transport=fail_continuation_transport;
    common_agent_runtime runtime(store,planner,executor,reviewer,&tools);
    common_plan_state method;method.kind=common_plan_kind::blueprint;method.id="development-method";
    method.goal="Inspect local code and documentation";method.success_criteria="Both sources inspected";
    method.source_revision="test@v1";method.phase_review_required=true;
    method.steps={{"orient","Orient","Inspect local source"},{"knowledge","Knowledge","Inspect applicable documentation"}};
    method.steps[1].depends_on={"orient"};
    common_agent_request request;request.prompt=method.goal;request.blueprint_definition=method;
    request.enable_memory=false;request.max_iterations=execution_limit;request.max_tool_batches=tool_limit;
    request.max_reflection_rounds=1; // Phase continuation must not consume the final verdict budget.
    // max_iterations includes an additional method allowance. Model an actual
    // last execution round with the host's carried absolute budget instead.
    if (execution_limit==1) request.carried_continuation_budget=common_agent_continuation_budget{1,tool_limit,16,16};
    auto result=runtime.run(request);
    if (close_all_after_local) {
        require(result.error.empty() && result.response=="Inspected evidence and stated limits.",
            "accepted compact work review did not advance to a verified final answer: "+result.error);
        require(executor.drafts==1 && reviewer.work_reviews==1 && reviewer.answer_reviews==1 &&
            planner.calls==1 && tools.executed==(connected_chain ? std::vector<std::string>{"repository.read","web.fetch"} : std::vector<std::string>{"repository.read"}),
            "work-review completion skipped final review, repeated tools or replanned closed phases");
        return *store.get("method-test",error);
    }
    if (storage_limit==2) {
        require(result.plan_storage_exhausted && result.remaining_continuation_budget.has_value(),
            "capacity stop did not retain its remaining task budget");
        require(result.remaining_continuation_budget->executions_remaining<execution_limit + method.steps.size()*2 &&
            result.remaining_continuation_budget->tool_calls_remaining<tool_limit,
            "capacity handoff replenished consumed task budget");
        return *store.get("method-test",error);
    }
    if (execution_limit == 1 || tool_limit == 1) {
        require(result.limit_reached &&
            ((!result.error.empty() && result.response.empty()) ||
             (result.error.empty() && result.response=="Inspected evidence and stated limits.")),
            "exhausted continuation neither retained a limit nor returned the bounded evidence answer: "+result.error);
        require(tools.executed == std::vector<std::string>{"repository.read"} &&
            planner.calls == 1u,
            "exhausted budget executed work or planned a slice with no execution round: execution_limit="+
                std::to_string(execution_limit)+" tool_limit="+std::to_string(tool_limit)+" planner_calls="+
                std::to_string(planner.calls)+" executed="+json(tools.executed).dump());
        auto stopped=store.get("method-test",error);
        require(stopped && common_agent_method_has_remaining(*stopped) &&
            std::none_of(stopped->steps.begin(),stopped->steps.end(),[](const auto & step) {
                return step.tool_call && step.tool_call->name=="web.fetch";
            }), "unrunnable continuation mutated the saved plan");
        return *stopped;
    }
    if (reject_all_continuations || fail_continuation_transport) {
        require(!result.error.empty() && planner.calls==(fail_continuation_transport?2u:3u) &&
            tools.executed==std::vector<std::string>{"repository.read"},
            "invalid continuation was executed, transport retried or validation repair was unbounded");
        auto stopped=store.get("method-test",error);
        require(stopped && common_agent_method_has_remaining(*stopped),
            "rejected continuation closed unresolved method work");
        return *stopped;
    }
    require(result.error.empty() && !result.response.empty(),"real runtime method continuation failed: "+result.error);
    require(planner.calls==(reject_first_continuation?3u:2u) && tools.executed==std::vector<std::string>{"repository.read","web.fetch"},
        "method did not execute exactly one local slice followed by one external slice");
    auto saved=store.get("method-test",error);require(saved && saved->phase_review_required &&
        !common_agent_method_has_remaining(*saved),"method progress did not persist in the ordinary plan");
    const auto continuation=std::find_if(saved->steps.begin(),saved->steps.end(),[](const auto & step) {
        return step.tool_call && step.tool_call->name=="web.fetch";
    });
    require(continuation!=saved->steps.end() && continuation->semantic_alias=="source-choice" &&
        continuation->method_phase_id==saved->id+":knowledge" && continuation->method_turn_id==request.turn_id,
        "method provenance replaced the model alias or was not retained in the plan");
    require(common_agent_render_method_progress(*saved).find("Applicable primary source")!=std::string::npos,
        "retained context lost phase provenance");

    return *saved;
}
} // namespace method_phase_scenario
