#include "agent/interaction.h"
#include "agent/interaction-runtime.h"
#include "agent/adaptation/adaptation-observer.h"
#include "agent/interaction-native.h"
#include "agent/operation-review.h"
#include "agent/interaction-research.h"
#include "agent/agent-runtime-context.h"
#include "agent/agent-runtime.h"
#include "agent/tooling/registry/tool-registry.h"
#include "agent/learning/memory-learning.h"
#include "memory/memory-in-memory.h"
#include "plan/plan-in-memory.h"
#include "plan/plan-goal.h"
#include "test-tool-runtime-registry-adapter.h"

#include <algorithm>
#include <cassert>
#include <nlohmann/json.hpp>

class planner final : public common_planner {
public:
    int calls = 0;
    std::string last_prompt;

    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        ++calls;
        last_prompt=request.prompt;
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "turn-1";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";
        common_plan_step step{"lookup", "Lookup", "Get facts"};
        step.status = common_plan_step_status::active;
        step.selected_tool = "lookup";
        step.tool_call = common_plan_tool_call{"lookup", R"({"id":"status"})"};
        proposal.plan.steps.push_back(std::move(step));
        proposal.plan.active_step_id = "lookup";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class native_question_planner final : public common_planner {
public:
    bool review_operation = false;
    planner base;
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        auto proposal = base.create_plan(request, error);
        auto & step = proposal.plan.steps.front();
        if (review_operation) {
            step.selected_tool = "reviewed.write";
            step.tool_call = common_plan_tool_call{"reviewed.write", "{}"};
            return proposal;
        }
        step.selected_tool = "interaction.request";
        step.tool_call = common_plan_tool_call{"interaction.request", R"({"title":"Choose scope","message":"Which scope?","schema":{"type":"object","properties":{"scope":{"type":"string"}},"required":["scope"]}})"};
        return proposal;
    }
};

class executor final : public common_action_executor {
public:
    std::string last_prompt, original_prompt;
    std::string generate_draft(const common_agent_request & request, const common_plan_state &, const std::vector<std::string> &, std::string & error) override {
        last_prompt=request.prompt;original_prompt=request.original_user_prompt.value_or("");
        error.clear();
        return "draft";
    }
};

class metadata_executor final : public common_action_executor {
public:
    std::string generate_draft(const common_agent_request &, const common_plan_state &, const std::vector<std::string> &, std::string & error) override {
        error.clear();
        return "draft";
    }
    common_agent_generated_text_result generate_draft_result(
            const common_agent_request &,
            const common_plan_state &,
            const std::vector<std::string> &,
            std::string & error) override {
        error.clear();
        common_agent_generated_text_result result;
        result.content = "draft";
        result.decoded_tokens = 11;
        result.status = common_agent_generation_status::completed;
        result.stop_reason = common_agent_generation_stop_reason::eos;
        return result;
    }
    std::string generate_reasoning(const common_agent_request &, const common_plan_state &, const common_plan_step &, std::string & error) override {
        error.clear();
        return R"({"summary":"reasoned"})";
    }
    common_agent_generated_text_result generate_reasoning_result(
            const common_agent_request &,
            const common_plan_state &,
            const common_plan_step &,
            std::string & error) override {
        error.clear();
        common_agent_generated_text_result result;
        result.content = R"({"summary":"reasoned"})";
        result.decoded_tokens = 7;
        result.status = common_agent_generation_status::completed;
        result.stop_reason = common_agent_generation_stop_reason::json_schema;
        return result;
    }
};

class limited_draft_executor final : public common_action_executor {
public:
    int calls = 0;
    std::string generate_draft(const common_agent_request &, const common_plan_state &,
            const std::vector<std::string> &, std::string & error) override {
        error.clear();
        return "unused";
    }
    common_agent_generated_text_result generate_draft_result(const common_agent_request &,
            const common_plan_state &, const std::vector<std::string> & guidance, std::string & error) override {
        error.clear();
        ++calls;
        common_agent_generated_text_result result;
        result.status = common_agent_generation_status::completed;
        result.stop_reason = calls == 1 ? common_agent_generation_stop_reason::limit : common_agent_generation_stop_reason::eos;
        result.content = calls == 1 ? "unfinished" : "complete";
        if (calls > 1) assert(!guidance.empty());
        return result;
    }
};

class reasoning_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "reasoning-turn";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";
        common_plan_step orient{"orient", "Orient", "Inspect the request"};
        orient.mode = common_plan_step_mode::reasoning;
        orient.status = common_plan_step_status::active;
        common_plan_step answer{"answer", "Answer", "Return the answer"};
        answer.mode = common_plan_step_mode::final_response;
        answer.depends_on = {"orient"};
        proposal.plan.steps = {orient, answer};
        proposal.plan.active_step_id = "orient";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class metadata_reasoning_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        return create_plan_result(request, error);
    }
    common_plan_proposal create_plan_result(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "metadata-turn";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";
        common_plan_step orient{"orient", "Orient", "Inspect the request"};
        orient.mode = common_plan_step_mode::reasoning;
        orient.status = common_plan_step_status::active;
        common_plan_step answer{"answer", "Answer", "Return the answer"};
        answer.mode = common_plan_step_mode::final_response;
        answer.depends_on = {"orient"};
        proposal.plan.steps = {orient, answer};
        proposal.plan.active_step_id = "orient";
        proposal.plan.status = common_plan_status::active;
        proposal.generation = common_agent_generated_text_result{
            R"({"goal":"inspect"})",
            5,
            common_agent_generation_status::completed,
            common_agent_generation_stop_reason::json_schema,
            {},
        };
        return proposal;
    }
};

class mixed_initial_plan_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "mixed-initial";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";
        proposal.plan.status = common_plan_status::active;

        common_plan_step lookup{"lookup", "Lookup", "Get facts"};
        lookup.status = common_plan_step_status::active;
        lookup.selected_tool = "lookup";
        lookup.tool_call = common_plan_tool_call{"lookup", R"({"id":"status"})"};
        common_plan_operation add_lookup;
        add_lookup.kind = common_plan_operation_kind::add_step;
        lookup.status = common_plan_step_status::pending;
        add_lookup.step = std::move(lookup);
        proposal.operations.push_back(std::move(add_lookup));
        return proposal;
    }
};

class blocked_evidence_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "blocked-evidence-turn";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";
        proposal.plan.status = common_plan_status::active;
        common_plan_step step{"lookup", "Lookup", "Read the required source"};
        step.selected_tool = "lookup";
        step.tool_call = common_plan_tool_call{"lookup", "{}"};
        step.required_evidence = {"source-observation"};
        proposal.plan.steps.push_back(std::move(step));
        return proposal;
    }
};

class invalid_tool_arguments_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "invalid-tool-arguments";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";
        common_plan_step step{"lookup", "Lookup", "Get facts"};
        step.status = common_plan_step_status::active;
        step.selected_tool = "lookup";
        step.tool_call = common_plan_tool_call{"lookup", R"({"id":"status","tool":"lookup"})"};
        proposal.plan.steps.push_back(std::move(step));
        proposal.plan.active_step_id = "lookup";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class failed_then_pending_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "failed-with-pending";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.success_criteria = "answer";

        common_plan_step failed{"lookup", "Lookup", "Get facts"};
        failed.status = common_plan_step_status::active;
        failed.selected_tool = "lookup";
        failed.tool_call = common_plan_tool_call{"lookup", R"({"id":"missing"})"};

        common_plan_step pending{"follow-up", "Follow up", "Continue after lookup"};
        pending.selected_tool = "lookup";
        pending.tool_call = common_plan_tool_call{"lookup", R"({"id":"status"})"};

        proposal.plan.steps = {std::move(failed), std::move(pending)};
        proposal.plan.active_step_id = "lookup";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class unstructured_reasoning_executor final : public common_action_executor {
public:
    std::string generate_draft(const common_agent_request &, const common_plan_state &, const std::vector<std::string> &, std::string & error) override {
        error.clear();
        return "draft";
    }
    std::string generate_reasoning(const common_agent_request &, const common_plan_state &, const common_plan_step &, std::string & error) override {
        error.clear();
        return "inspection completed";
    }
};

class reflector final : public common_reflection_engine {
public:
    std::string last_prompt;
    common_reflection_result evaluate(const common_agent_request & request, const common_plan_state &, const std::string &, std::string & error) override {
        last_prompt=request.prompt;
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        return result;
    }
};

class counting_reflector final : public common_reflection_engine {
public:
    int calls = 0;

    common_reflection_result evaluate(const common_agent_request &, const common_plan_state &, const std::string &, std::string & error) override {
        ++calls;
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        return result;
    }
};

class research_escalating_reflector final : public common_reflection_engine {
public:
    int calls = 0;
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state &, const std::string &, std::string & error) override {
        error.clear(); common_reflection_result result;
        result.decision = calls++ == 0 ? common_reflection_decision::revise : common_reflection_decision::abort;
        result.next_action = calls == 1 ? common_agent_reflection_next_action::escalate_research : common_agent_reflection_next_action::fail_bounded;
        result.ready_to_answer = false;
        result.revision_guidance = {calls == 1 ? "Verify the source selected by the user" : "User declined further acquisition"};
        return result;
    }
};

class ambiguous_accept_reflector final : public common_reflection_engine {
public:
    int calls = 0;
    bool repeat_ambiguity = false;
    common_reflection_result evaluate(const common_agent_request & request, const common_plan_state &,
            const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        ++calls;
        if (calls > 1) {
            assert(request.reflection_followup_context.find("Return the verified result") != std::string::npos);
            assert(request.prompt == "answer");
            if (!repeat_ambiguity) {
                common_plan_operation completed;
                completed.kind = common_plan_operation_kind::complete_step;
                completed.step_id = "lookup";
                result.proposed_plan_operations.push_back(completed);
            }
        }
        if (calls == 1 || repeat_ambiguity) {
            common_plan_operation completed;
            completed.kind = common_plan_operation_kind::complete_step;
            completed.step_id = "lookup";
            result.proposed_plan_operations.push_back(completed);
            common_plan_operation next;
            next.kind = common_plan_operation_kind::set_next_action;
            next.value = "Return the verified result";
            result.proposed_plan_operations.push_back(next);
        }
        return result;
    }
};

class completed_step_reflector final : public common_reflection_engine {
public:
    bool include_unknown = false;
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state & plan,
            const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        result.next_action = common_agent_reflection_next_action::accept;
        common_plan_operation complete;
        complete.kind = common_plan_operation_kind::complete_step;
        complete.step_id = "lookup";
        result.proposed_plan_operations.push_back(complete);
        if (plan.active_step_id) {
            complete.step_id = *plan.active_step_id;
            result.proposed_plan_operations.push_back(complete);
        }
        if (include_unknown) {
            complete.step_id = "unknown-step";
            result.proposed_plan_operations.push_back(complete);
        }
        return result;
    }
};

class revise_completed_step_reflector final : public common_reflection_engine {
public:
    int calls = 0;
    common_reflection_result evaluate(const common_agent_request & request, const common_plan_state & plan,
            const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        if (++calls == 1) {
            result.decision = common_reflection_decision::revise;
            result.next_action = common_agent_reflection_next_action::revise_response;
            result.revision_guidance.push_back("Complete the answer.");
            common_plan_operation complete;
            complete.kind = common_plan_operation_kind::complete_step;
            complete.step_id = "lookup";
            result.proposed_plan_operations.push_back(complete);
            if (plan.active_step_id) {
                common_plan_operation activate;
                activate.kind = common_plan_operation_kind::activate_step;
                activate.step_id = *plan.active_step_id;
                result.proposed_plan_operations.push_back(activate);
            }
        } else {
            result.decision = common_reflection_decision::accept;
            result.next_action = common_agent_reflection_next_action::accept;
            result.ready_to_answer = true;
            for (const auto & issue : request.review_checklist.blocking)
                result.resolved_issue_ids.push_back(issue.id);
        }
        return result;
    }
};

class context_overflow_reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state &, const std::string &, std::string & error) override {
        error = "model reflection generation failed (status=errored, stop=error): request (3174 tokens) exceeds the available context size (3072 tokens)";
        return {};
    }
};

class hint_reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state &, const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        result.confidence = 0.9f;
        result.learning_hint = common_reflection_learning_hint{"tool_precondition", "Verify a path before reading it.", 0.8f};
        return result;
    }
};

class metadata_reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request & request, const common_plan_state & plan, const std::string & draft, std::string & error) override {
        return evaluate_result(request, plan, draft, error);
    }
    common_reflection_result evaluate_result(
            const common_agent_request &,
            const common_plan_state &,
            const std::string &,
            std::string & error) override {
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        result.generation = common_agent_generated_text_result{
            R"({"decision":"accept"})",
            3,
            common_agent_generation_status::completed,
            common_agent_generation_stop_reason::json_schema,
            {},
        };
        return result;
    }
};

class learner_extractor final : public common_memory_candidate_extractor {
public:
    common_memory_candidate_result extract(const common_agent_request &, const common_plan_state &, const common_agent_result &, std::string & error) override {
        error.clear();
        common_memory_candidate candidate;
        candidate.kind = common_memory_kind::procedure;
        candidate.content = "Verify a persisted plan by resuming it in a later process.";
        candidate.rationale = "Explicit reusable verification rule.";
        candidate.importance = 0.8f;
        candidate.confidence = 0.9f;
        candidate.expected_reuse = 0.8f;
        candidate.source_plan_step_ids = {"lookup"};
        return {{candidate}, "explicit user rule"};
    }
};

int main() {
    common_plan_in_memory_store store;
    std::string error;
    assert(store.open("", error));
    common_tool_registry tools;
    common_registered_tool tool;
    tool.name = "lookup";
    tool.arguments_schema = R"({"type":"object","additionalProperties":false,"required":["id"],"properties":{"id":{"type":"string"}}})";
    tool.handler = [](const std::string &) { return common_tool_execution_result::success("current status"); };
    assert(tools.register_tool(std::move(tool), error));

    planner p;
    executor e;
    reflector r;
    test_tool_runtime_registry_adapter tool_runtime(tools);
    common_agent_runtime runtime(store, p, e, r, &tool_runtime);
    common_agent_request request;
    request.prompt = "answer";
    request.session_id = "s";
    request.namespace_id = "tenant-a";
    request.project_id = "project-a";
    request.plan_scope = common_plan_scope::project;

    const auto created = runtime.run(request);
    assert(created.error.empty() && created.response == "draft");
    const auto completed_plan = store.get("turn-1", error);
    assert(completed_plan && completed_plan->purpose == request.prompt);
    assert(common_plan_evaluate_goal(*completed_plan).evidence_sufficient);
    assert(created.plan_id && *created.plan_id == "turn-1" && created.reflected);
    const auto plan = store.get("turn-1", error);
    assert(plan && plan->scope == common_plan_scope::project && plan->namespace_id == "tenant-a" && plan->project_id == "project-a" && plan->observations.size() == 1 && plan->observations[0].summary == "current status");

    {
        common_plan_in_memory_store paused_store; assert(paused_store.open("", error));
        planner paused_planner; counting_reflector paused_reflector;
        auto interaction = std::make_shared<common_agent_interaction_state>();
        common_tool_registry paused_tools; common_registered_tool pending_tool;
        pending_tool.name = "lookup"; pending_tool.arguments_schema = R"({"type":"object"})";
        int effects = 0;
        pending_tool.handler = [&](const std::string &) {
            if (!interaction->responses("ask")) {
                const nlohmann::ordered_json questions = {{"answer", {{"method", "elicitation/create"}, {"params", {{"message", "Continue?"},
                    {"requestedSchema", {{"type", "object"}, {"properties", {{"continue", {{"type", "boolean"}}}}},
                        {"required", nlohmann::ordered_json::array({"continue"})}}}}}}}};
                assert(interaction->require("ask", questions, "opaque", "", error));
                return common_tool_execution_result::failure("pending", common_tool_failure_class::execution, false, "awaiting input");
            }
            ++effects; return common_tool_execution_result::success("current status");
        };
        assert(paused_tools.register_tool(std::move(pending_tool), error));
        test_tool_runtime_registry_adapter paused_adapter(paused_tools);
        common_agent_runtime paused_runtime(paused_store, paused_planner, e, paused_reflector, &paused_adapter);
        auto paused_request = request; paused_request.interaction = interaction;
        paused_request.max_tool_batches = 4; paused_request.max_iterations = 4;
        const auto suspended = paused_runtime.run(paused_request);
        assert(suspended.error.empty() && suspended.input_required && suspended.response.empty() && effects == 0);
        assert(suspended.failures.empty() && !paused_reflector.calls && suspended.remaining_continuation_budget);
        const auto paused_plan = paused_store.get(*suspended.plan_id, error);
        assert(paused_plan && paused_plan->steps[0].status != common_plan_step_status::completed);
        assert(common_agent_input_plan_wait_turn(*paused_plan).has_value());
        auto unrelated = paused_request; unrelated.interaction.reset(); unrelated.plan_id = suspended.plan_id; unrelated.turn_id = "other-assignment";
        const auto rejected_resume = paused_runtime.run(unrelated);
        assert(rejected_resume.error.find("awaiting input") != std::string::npos && !effects && paused_planner.calls == 1);
        const auto pending = interaction->pending();
        assert(interaction->apply(pending->revision, {{"answer", {{"action", "accept"}, {"content", {{"continue", true}}}}}}, error));
        paused_request.plan_id = suspended.plan_id;
        paused_request.carried_continuation_budget = suspended.remaining_continuation_budget;
        const auto resumed = paused_runtime.run(paused_request);
        assert(resumed.error.empty() && !resumed.input_required && effects == 1 && paused_planner.calls == 1 && resumed.response == "draft");
    }

    for (const bool restored_late_frame : {false, true}) {
        common_plan_in_memory_store question_store; assert(question_store.open("", error));
        native_question_planner question_planner; counting_reflector question_reflector;
        auto interaction = std::make_shared<common_agent_interaction_state>();
        common_tool_registry question_tools; common_registered_tool question_tool;
        question_tool.name = "interaction.request"; question_tool.arguments_schema = R"({"type":"object"})";
        question_tool.handler = [&](const std::string & args) { return common_agent_request_native_interaction(interaction, args); };
        assert(question_tools.register_tool(std::move(question_tool), error));
        test_tool_runtime_registry_adapter adapter(question_tools);
        class checkpoint_executor final : public common_action_executor {
        public:
            bool verify = false;
            std::string generate_draft(const common_agent_request & request, const common_plan_state &,
                    const std::vector<std::string> & guidance, std::string & error) override {
                error.clear();
                if (verify) {
                    assert(request.deliberation_policy.mode == common_agent_thinking_mode::deliberate &&
                        request.deliberation_policy.max_escalations == 0 && request.max_reflection_rounds == 2 && request.max_tool_batches == 0);
                    assert(std::find(guidance.begin(), guidance.end(), "Retained review guidance") != guidance.end());
                }
                return "draft";
            }
        } checked_executor;
        checked_executor.verify = restored_late_frame;
        common_agent_runtime runtime(question_store, question_planner, checked_executor, question_reflector, &adapter);
        auto turn = request; turn.interaction = interaction; turn.max_tool_batches = 1; turn.max_iterations = 4;
        const auto waiting = runtime.run(turn);
        assert(waiting.input_required && waiting.error.empty() && waiting.remaining_continuation_budget);
        assert(waiting.remaining_continuation_budget->tool_calls_remaining == 0);
        auto saved = *interaction->continuation(); assert(saved.runtime);
        if (restored_late_frame) {
            // A host-produced frame consumer test; the real producer is
            // exercised separately through reflection/research below.
            auto frame = std::make_shared<common_agent_interaction_runtime_checkpoint>(*saved.runtime);
            frame->late_escalation_used = true; frame->policy.mode = common_agent_thinking_mode::deliberate;
            frame->policy.max_escalations = 0; frame->max_reflection_rounds = 2;
            frame->guidance = {"Retained review guidance"}; saved.runtime = frame;
            interaction->checkpoint(saved);
        }
        const auto pending = interaction->pending(); assert(pending);
        assert(interaction->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"scope", "runtime"}}}}}}, error));
        turn.plan_id = waiting.plan_id; turn.carried_continuation_budget = waiting.remaining_continuation_budget;
        auto wrong_scope = turn; wrong_scope.project_id = "other-project";
        assert(runtime.run(wrong_scope).error.find("checkpoint") != std::string::npos && question_planner.base.calls == 1);
        const auto completed = runtime.run(turn);
        assert(completed.error.empty() && !completed.input_required && completed.response == "draft");
        assert(question_planner.base.calls == 1 && !interaction->pending());
    }

    {
        common_plan_in_memory_store review_store; assert(review_store.open("", error));
        native_question_planner review_planner; review_planner.review_operation = true;
        counting_reflector review_reflector;
        auto state = std::make_shared<common_agent_interaction_state>(common_agent_interaction_host_surface::trusted_review);
        common_tool_registry registry; common_registered_tool tool;
        int effects = 0;
        tool.name = "reviewed.write"; tool.arguments_schema = R"({"type":"object"})";
        tool.handler = [&](const std::string &) {
            const auto reviewed = common_agent_review_operation(state, common_agent_operation_review_mode::ask,
                {"reviewed.write", {{"before", "hash-a"}, {"after", "hash-b"}}, {{"path", "file.cpp"}}});
            if (reviewed.status == common_agent_operation_review_status::waiting)
                return common_tool_execution_result::success(R"({"status":"input_required"})");
            if (reviewed.status != common_agent_operation_review_status::permitted || !reviewed.dispatch || !reviewed.dispatch())
                return common_tool_execution_result::failure("review.denied", common_tool_failure_class::policy, false, "Review denied");
            ++effects;
            return common_tool_execution_result::success(R"({"status":"applied"})");
        };
        assert(registry.register_tool(std::move(tool), error));
        test_tool_runtime_registry_adapter adapter(registry);
        common_agent_runtime runtime(review_store, review_planner, e, review_reflector, &adapter);
        auto turn = request; turn.interaction = state; turn.max_tool_batches = 1; turn.max_iterations = 4;
        const auto waiting = runtime.run(turn);
        assert(waiting.input_required && waiting.error.empty() && effects == 0 && waiting.remaining_continuation_budget &&
            waiting.remaining_continuation_budget->tool_calls_remaining == 0);
        const auto pending = state->pending(); assert(pending);
        assert(state->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"confirm", true}}}}}}, error,
            common_agent_interaction_reply_authority::first_party_user));
        turn.plan_id = waiting.plan_id; turn.carried_continuation_budget = waiting.remaining_continuation_budget;
        const auto completed = runtime.run(turn);
        assert(completed.error.empty() && !completed.input_required && effects == 1 && completed.response == "draft" && review_planner.base.calls == 1);
    }

    for (const bool earlier_question : {false, true}) {
        // Real reflection -> authorized research -> native input suspension.
        // The user can decline acquisition; that is a bounded outcome, not a
        // license to rerun completed tools or request another escalation.
        common_plan_in_memory_store late_store; assert(late_store.open("", error));
        planner late_planner; research_escalating_reflector late_reflector;
        auto state = std::make_shared<common_agent_interaction_state>();
        common_tool_registry registry;
        int lookups = 0;
        common_registered_tool lookup; lookup.name = "lookup"; lookup.arguments_schema = R"({"type":"object"})";
        lookup.handler = [&](const std::string &) {
            if (earlier_question && state->native_answers().empty()) return common_agent_request_native_interaction(state,
                R"({"title":"Initial scope","message":"Which scope?","schema":{"type":"object","properties":{"scope":{"type":"string"}}}})");
            ++lookups; auto output = common_tool_execution_result::success("current status");
            output.learning_signals.push_back({common_learning_signal_type::reflection_hint, {}, {}, {}, {}, "Fixture signal before input"});
            return output;
        };
        assert(registry.register_tool(std::move(lookup), error));
        common_registered_tool question; question.name = "interaction.request"; question.arguments_schema = R"({"type":"object"})";
        question.handler = [state](const std::string & args) { return common_agent_request_native_interaction(state, args); };
        assert(registry.register_tool(std::move(question), error));
        test_tool_runtime_registry_adapter adapter(registry);
        common_agent_runtime runtime(late_store, late_planner, e, late_reflector, &adapter);
        class observing_adaptation final : public common_agent_adaptation_observer {
        public:
            int calls = 0;
            bool observe(const common_agent_request &, const common_plan_state &, const common_agent_result &, std::string &) override {
                ++calls; return true;
            }
        } adaptation;
        runtime.set_adaptation_observer(&adaptation);
        auto turn = request; turn.interaction = state; turn.turn_id = "late-question";
        turn.max_tool_batches = 4; turn.max_iterations = 3;
        turn.research_select_tool = [state, earlier_question](const auto &, auto &, const auto &, const auto *, const auto &,
                auto & call, auto & message, auto & failure) {
            failure.clear(); message = "Select a source before acquisition";
            if (state->native_answers().size() > size_t(earlier_question)) { call.reset(); message = "User declined further acquisition"; return true; }
            call = common_agent_tool_call{"interaction.request", R"({"title":"Choose source","message":"Continue research?","schema":{"type":"object","properties":{"source":{"type":"string"}}}})"};
            return true;
        };
        if (earlier_question) {
            const auto first = runtime.run(turn);
            assert(first.input_required && first.error.empty() && lookups == 0 && late_reflector.calls == 0);
            const auto pending = state->pending(); assert(pending);
            assert(state->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"scope", "local"}}}}}}, error));
            turn.plan_id = first.plan_id; turn.carried_continuation_budget = first.remaining_continuation_budget;
        }
        const auto waiting = runtime.run(turn);
        assert(waiting.input_required && waiting.error.empty() && waiting.response.empty() && lookups == 1 && late_reflector.calls == 1);
        assert(!waiting.learning_signals.empty() && adaptation.calls == 0);
        const auto saved = state->continuation();
        assert(saved && saved->runtime && saved->runtime->late_escalation_used &&
            saved->stage == common_agent_interaction_stage::research_phase && saved->runtime->last_complete_draft == "draft" &&
            saved->runtime->policy.mode == common_agent_thinking_mode::research && saved->reviews_used == 1 &&
            saved->runtime->executed_step_ids.count("lookup") && saved->runtime->max_reflection_rounds > turn.max_reflection_rounds);
        const auto pending = state->pending(); assert(pending);
        assert(state->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "decline"}}}}, error));
        turn.plan_id = waiting.plan_id; turn.carried_continuation_budget = waiting.remaining_continuation_budget;
        assert(waiting.research_workspace_checkpoint);
        turn.research_workspace_seed = waiting.research_workspace_checkpoint->workspace;
        const auto completed = runtime.run(turn);
        assert(!completed.input_required && !state->pending() && lookups == 1 && late_planner.calls == 1);
        assert(completed.error.find("reflection could not establish a supported answer") == 0);
        assert(completed.review_progress && !completed.review_progress->blocked_reason.empty());
        const auto final_plan = late_store.get(*waiting.plan_id, error); assert(final_plan);
        assert(!common_agent_input_plan_wait_turn(*final_plan));
        assert(std::none_of(completed.events.begin(), completed.events.end(), [](const auto & event) {
            return event.type == common_agent_event_type::thinking_escalation_allowed;
        }));
    }

    {
        common_plan_in_memory_store phase_store; assert(phase_store.open("", error));
        common_plan_state phase_plan; phase_plan.id = "research-input-plan"; phase_plan.session_id = request.session_id;
        phase_plan.goal = "Preserve the investigation"; phase_plan.success_criteria = "evidence";
        common_plan_step done{"done", "Inspect", "Already inspected"}; done.status = common_plan_step_status::completed;
        phase_plan.steps.push_back(done); phase_plan.status = common_plan_status::active;
        assert(phase_store.create(phase_plan, error)); phase_plan = *phase_store.get(phase_plan.id, error);
        auto input_request = request; input_request.interaction = std::make_shared<common_agent_interaction_state>();
        input_request.carried_continuation_budget = common_agent_continuation_budget{1, 2, 0, 4};
        auto state = input_request.interaction;
        state->bind_operation("research:gap");
        assert(common_agent_request_native_interaction(state, R"({"title":"Choose source","message":"Which source?","schema":{"type":"object","properties":{"source":{"type":"string"}},"required":["source"]}})").ok);
        common_agent_result phase_result;
        common_agent_runtime_turn_context context{input_request, phase_result, error, nullptr, r};
        context.plan_store = &phase_store; context.outer_plan = &phase_plan;
        context.research_workspace.emplace();
        common_agent_research_task acquisition; acquisition.task_id = "acquire"; acquisition.status = common_agent_research_task_status::active;
        context.research_workspace->tasks.push_back(acquisition);
        state->checkpoint({phase_plan.id, input_request.turn_id, phase_plan.version, {1, 2, 0, 4}, 3, 2});
        assert(common_agent_pause_research_input(context, {3, 5, 2, 8}));
        assert(phase_result.input_required && state->continuation()->stage == common_agent_interaction_stage::research_phase);
        assert(state->continuation()->reviews_used == 3 && state->continuation()->grounding_revisions_used == 2);
        assert(state->continuation()->research_task_id == "acquire" && state->continuation()->budget.executions_remaining == 1 &&
            state->continuation()->budget.tool_calls_remaining == 2);
        assert(common_agent_input_plan_wait_turn(phase_plan) == input_request.turn_id);
        common_plan_operation forged; forged.kind = common_plan_operation_kind::record_observation;
        forged.plan_id = phase_plan.id; forged.expected_version = phase_plan.version;
        forged.observation = common_plan_observation{"forged", "host_input_resolved", R"({"question_key":"research:gap:native"})", 1.0f};
        assert(!phase_store.apply(forged, phase_plan, error)); error.clear();
        const auto pending = state->pending();
        assert(state->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"source", "repository"}}}}}}, error));
        assert(common_agent_resolve_research_input(context));
        assert(!common_agent_input_plan_wait_turn(phase_plan) && phase_plan.steps.front().status == common_plan_step_status::completed);
        assert(state->native_answers().dump().find("repository") != std::string::npos);
        assert(state->continuation()->stage == common_agent_interaction_stage::saved_plan &&
            state->continuation()->plan_version == phase_plan.version);
        phase_result = {}; context.late_escalation_used = true; error.clear();
        state->bind_operation("research:unsupported");
        assert(common_agent_request_native_interaction(state, R"({"title":"Question","message":"Continue?","schema":{"type":"object","properties":{}}})").ok);
        assert(!common_agent_pause_research_input(context, {1, 1, 0, 0}) && !state->pending() && !phase_result.input_required);
        assert(phase_result.error.find("review checkpoint") != std::string::npos);
    }

    {
        common_plan_in_memory_store limited_store;
        assert(limited_store.open("", error));
        planner limited_planner;
        limited_draft_executor limited_executor;
        common_agent_runtime limited_runtime(limited_store, limited_planner, limited_executor, r, &tool_runtime);
        auto limited_request = request;
        limited_request.max_reflection_rounds = 2;
        limited_request.max_iterations = 6;
        const auto outcome = limited_runtime.run(limited_request);
        assert(outcome.error.empty() && outcome.response == "complete" && limited_executor.calls == 2);
    }
    {
        common_plan_in_memory_store limited_store;
        assert(limited_store.open("", error));
        planner limited_planner;
        limited_draft_executor limited_executor;
        common_agent_runtime limited_runtime(limited_store, limited_planner, limited_executor, r, &tool_runtime);
        auto limited_request = request;
        limited_request.enable_reflection = false;
        limited_request.max_iterations = 6;
        const auto outcome = limited_runtime.run(limited_request);
        assert(outcome.error.empty() && outcome.response == "unfinished" && outcome.limit_reached && limited_executor.calls == 1);
        assert(outcome.response_generation_status == common_agent_generation_status::completed);
        assert(outcome.response_stop_reason == common_agent_generation_stop_reason::limit);
    }

    {
        common_plan_in_memory_store handoff_store;
        assert(handoff_store.open("", error));
        planner handoff_planner;
        common_agent_runtime handoff_runtime(handoff_store, handoff_planner, e, r, &tool_runtime);
        auto handoff_request = request;
        handoff_request.plan_id.reset();
        handoff_request.yield_after_plan_creation = true;
        const auto handoff = handoff_runtime.run(handoff_request);
        assert(handoff.error.empty() && handoff.plan_ready_for_resource_chunks && handoff.plan_id);
        const auto saved = handoff_store.get(*handoff.plan_id, error);
        assert(saved && handoff_planner.calls == 1 && saved->observations.empty());
        handoff_request.plan_id = handoff.plan_id;
        handoff_request.yield_after_plan_creation = false;
        const auto continued = handoff_runtime.run(handoff_request);
        assert(continued.error.empty() && handoff_planner.calls == 1);
    }

    for (const size_t budget : {size_t{1}, size_t{2}}) {
        common_plan_in_memory_store followup_store;
        assert(followup_store.open("", error));
        planner followup_planner;
        ambiguous_accept_reflector followup_reflector;
        common_agent_runtime followup_runtime(followup_store, followup_planner, e, followup_reflector, &tool_runtime);
        auto followup_request = request;
        followup_request.max_reflection_rounds = budget;
        const auto outcome = followup_runtime.run(followup_request);
        if (budget == 1) {
            assert(followup_reflector.calls == 1 && outcome.response.empty());
            assert(outcome.error.find("review budget cannot resolve") != std::string::npos);
        } else {
            assert(followup_reflector.calls == 2 && outcome.error.empty() && outcome.response == "draft");
            assert(followup_planner.calls == 1);
        }
    }

    for (const bool include_unknown : {false, true}) {
        common_plan_in_memory_store completed_store;
        assert(completed_store.open("", error));
        planner completed_planner;
        completed_step_reflector completed_reflector;
        completed_reflector.include_unknown = include_unknown;
        common_agent_runtime completed_runtime(completed_store, completed_planner, e, completed_reflector, &tool_runtime);
        auto completed_request = request;
        completed_request.max_reflection_rounds = 1;
        const auto outcome = completed_runtime.run(completed_request);
        if (include_unknown) {
            assert(outcome.response.empty());
            assert(outcome.error.find("review budget cannot resolve") != std::string::npos);
        } else {
            assert(outcome.error.empty() && outcome.response == "draft");
        }
    }

    {
        common_plan_in_memory_store revise_store;
        assert(revise_store.open("", error));
        planner revise_planner;
        revise_completed_step_reflector revise_reflector;
        common_agent_runtime revise_runtime(revise_store, revise_planner, e, revise_reflector, &tool_runtime);
        auto revise_request = request;
        revise_request.max_reflection_rounds = 2;
        revise_request.max_iterations = 6;
        const auto outcome = revise_runtime.run(revise_request);
        assert(outcome.error.empty() && outcome.response == "draft" && revise_reflector.calls == 2);
    }

    common_plan_in_memory_store route_store;
    assert(route_store.open("", error));
    planner route_planner;
    common_agent_runtime route_runtime(route_store, route_planner, e, r, &tool_runtime);
    common_agent_request route_request = request;
    route_request.plan_id.reset();
    route_request.route_binding = common_plan_route_binding{
        "blueprint:dataset-analysis-v2:workflow:dataset-join",
        "dataset-analysis-v2", "bp-v2", "workflow://dataset/join", "wf-v2",
        "graph-v1", "envelope-v1", "policy-v1"};
    route_request.blueprint_plan_id = "blueprint-record-v2";
    route_request.selected_workflow = common_plan_workflow_binding{
        "workflow://dataset/join", "wf-v2"};
    common_plan_workflow_definition route_workflow_definition;
    route_workflow_definition.workflow_ref = "workflow://dataset/join";
    route_workflow_definition.workflow_revision = "wf-v2";
    route_request.workflow_definition = route_workflow_definition;
    const auto routed = route_runtime.run(route_request);
    assert(routed.error.empty());
    const auto routed_plan = route_store.get("turn-1", error);
    assert(routed_plan && routed_plan->route_binding &&
        routed_plan->route_binding->route_id == route_request.route_binding->route_id &&
        routed_plan->route_binding->execution_envelope_fingerprint == "envelope-v1" &&
        routed_plan->derived_from_plan_id == route_request.blueprint_plan_id &&
        routed_plan->selected_workflow && route_request.selected_workflow &&
        routed_plan->selected_workflow->workflow_ref == route_request.selected_workflow->workflow_ref &&
        routed_plan->selected_workflow->workflow_revision == route_request.selected_workflow->workflow_revision &&
        routed_plan->workflow_definition &&
        routed_plan->workflow_definition->workflow_ref == "workflow://dataset/join");

    common_plan_in_memory_store mixed_store;
    assert(mixed_store.open("", error));
    mixed_initial_plan_planner mixed_p;
    common_agent_runtime mixed_runtime(mixed_store, mixed_p, e, r, &tool_runtime);
    common_agent_request mixed_request = request;
    mixed_request.plan_id.reset();
    const auto mixed = mixed_runtime.run(mixed_request);
    assert(mixed.error.empty() && mixed.response == "draft");
    const auto mixed_plan = mixed_store.get("mixed-initial", error);
    assert(mixed_plan && mixed_plan->steps.size() == 2 && mixed_plan->steps.front().id == "lookup");
    assert(common_plan_step_effective_mode(mixed_plan->steps.back()) == common_plan_step_mode::final_response);
    assert(mixed_plan->steps.front().status == common_plan_step_status::completed);
    assert(mixed_plan->observations.size() == 1 && mixed_plan->observations.front().summary == "current status");

    common_plan_in_memory_store objective_store;
    assert(objective_store.open("", error));
    planner objective_planner;
    common_agent_runtime objective_runtime(objective_store, objective_planner, e, r, &tool_runtime);
    common_agent_request objective_request = request;
    objective_request.objective = common_agent_objective{"Explain the current status", "Return a verified status", {"Use the lookup result"}, {"Do not mutate repository state"}};
    const auto objective_result = objective_runtime.run(objective_request);
    assert(objective_result.error.empty());
    const auto objective_plan = objective_store.get("turn-1", error);
    assert(objective_plan && objective_plan->purpose == "Explain the current status" && objective_plan->success_criteria == "Use the lookup result");
    assert(objective_plan->constraints.size() == 1 && objective_plan->constraints.front().description == "Do not mutate repository state");

    request.plan_id = "turn-1";
    const auto resumed = runtime.run(request);
    assert(resumed.error.empty() && resumed.plan_id && *resumed.plan_id == "turn-1");
    assert(p.calls == 1 && std::any_of(resumed.events.begin(), resumed.events.end(), [](const auto & event) {
        return event.detail == "existing plan resumed";
    }));

    common_memory_in_memory_store memories;
    assert(memories.open("", error));
    learner_extractor extractor;
    common_memory_post_turn_learner learner(memories, extractor,
        [](const std::string &, std::vector<float> & embedding, std::string & embed_error) { embedding = {1.0f}; embed_error.clear(); return true; });
    request.project_id = "project-a";
    common_agent_runtime learning_runtime(store, p, e, r, &tool_runtime, &learner);
    const auto learned = learning_runtime.run(request);
    assert(learned.error.empty() && learned.learned_memory_candidate);
    assert(learned.memory_learning_summary.rfind("accepted:", 0) == 0);
    assert(!learned.events.empty() && learned.events.back().type == common_agent_event_type::memory_remembered);

    common_plan_in_memory_store reasoning_store;
    assert(reasoning_store.open("", error));
    reasoning_planner reasoning_p;
    unstructured_reasoning_executor reasoning_e;
    common_agent_runtime reasoning_runtime(reasoning_store, reasoning_p, reasoning_e, r);
    common_agent_request reasoning_request;
    reasoning_request.prompt = "inspect";
    reasoning_request.session_id = "s";
    reasoning_request.namespace_id = "tenant-a";
    reasoning_request.plan_scope = common_plan_scope::session;
    const auto reasoning_result = reasoning_runtime.run(reasoning_request);
    assert(reasoning_result.error.empty() && reasoning_result.response == "draft");
    const auto reasoning_plan = reasoning_store.get("reasoning-turn", error);
    assert(reasoning_plan && reasoning_plan->observations.size() == 1);
    assert(reasoning_plan->observations.front().summary.find("\"format\":\"unstructured\"") != std::string::npos);

    common_plan_in_memory_store reflection_overflow_store;
    assert(reflection_overflow_store.open("", error));
    context_overflow_reflector overflow_reflector;
    common_agent_runtime reflection_overflow_runtime(
        reflection_overflow_store, reasoning_p, reasoning_e, overflow_reflector);
    const auto reflection_overflow_result = reflection_overflow_runtime.run(reasoning_request);
    assert(reflection_overflow_result.response.empty());
    assert(reflection_overflow_result.error.find("reflection failed safely") != std::string::npos);
    assert(std::any_of(reflection_overflow_result.trace.begin(), reflection_overflow_result.trace.end(),
        [](const auto & trace) {
            return trace.detail.find("reflection failed safely") != std::string::npos;
        }));

    common_plan_in_memory_store hint_store;
    assert(hint_store.open("", error));
    hint_reflector hint_r;
    common_agent_runtime hint_runtime(hint_store, reasoning_p, reasoning_e, hint_r);
    common_agent_request hint_request = reasoning_request;
    hint_request.enable_reflection = true;
    const auto hinted = hint_runtime.run(hint_request);
    assert(hinted.error.empty() && hinted.response == "draft");
    assert(hinted.learning_signals.size() == 1 && hinted.learning_signals.front().type == common_learning_signal_type::reflection_hint);
    const auto hinted_plan = hint_store.get("reasoning-turn", error);
    assert(hinted_plan && hinted_plan->observations.size() == 2 && hinted_plan->observations.back().source == "reflection_hint");

    common_plan_in_memory_store correction_store;
    assert(correction_store.open("", error));
    planner correction_p;
    common_agent_runtime correction_runtime(correction_store, correction_p, e, r, &tool_runtime);
    common_agent_request correction_request = request;
    correction_request.plan_id.reset();
    correction_request.user_correction = common_agent_user_correction{"prior-turn-7", "Use the calculator result rather than mental arithmetic."};
    const auto corrected = correction_runtime.run(correction_request);
    assert(corrected.error.empty() && corrected.learning_signals.size() == 1);
    assert(corrected.learning_signals.front().type == common_learning_signal_type::user_correction);
    const auto correction_plan = correction_store.get("turn-1", error);
    assert(correction_plan && correction_plan->observations.size() == 2);
    assert(correction_plan->observations.front().source == "user_correction");
    assert(correction_plan->observations.front().summary.find("prior-turn-7") != std::string::npos);

    common_plan_in_memory_store concept_store;
    assert(concept_store.open("", error));
    common_agent_runtime concept_runtime(concept_store, correction_p, e, r, &tool_runtime);
    common_agent_request concept_request = request;
    concept_request.plan_id.reset();
    concept_request.user_taught_concept = common_agent_user_taught_concept{
        "prior-turn-8", "Group code that changes together by business capability."};
    const auto concept_taught = concept_runtime.run(concept_request);
    assert(concept_taught.error.empty() && concept_taught.learning_signals.size() == 1);
    assert(concept_taught.learning_signals.front().type == common_learning_signal_type::user_taught_concept);
    const auto concept_plan = concept_store.get("turn-1", error);
    assert(concept_plan && concept_plan->observations.size() == 2);
    assert(concept_plan->observations.front().source == "user_taught_concept");

    common_plan_in_memory_store failure_store;
    assert(failure_store.open("", error));
    common_tool_registry failing_tools;
    common_registered_tool failing_tool;
    failing_tool.name = "lookup";
    failing_tool.arguments_schema = R"({"type":"object","additionalProperties":false,"required":["id"],"properties":{"id":{"type":"string"}}})";
    failing_tool.handler = [](const std::string &) {
        return common_tool_execution_result::failure("tool.lookup.not_found", common_tool_failure_class::not_found, false,
            "Requested resource was not found.", "not found");
    };
    assert(failing_tools.register_tool(std::move(failing_tool), error));
    planner failing_p;
    test_tool_runtime_registry_adapter failing_tool_runtime(failing_tools);
    common_agent_runtime failure_runtime(failure_store, failing_p, e, r, &failing_tool_runtime);
    common_agent_request failure_request;
    failure_request.prompt = "inspect";
    failure_request.session_id = "s";
    failure_request.namespace_id = "tenant-a";
    failure_request.plan_scope = common_plan_scope::session;
    const auto failed_tool_run = failure_runtime.run(failure_request);
    assert(failed_tool_run.error == "final synthesis is blocked by an unrepaired failed tool step: lookup" && failed_tool_run.response.empty());
    assert(failed_tool_run.learning_signals.size() == 1);
    const auto & failure_signal = failed_tool_run.learning_signals.front();
    assert(failure_signal.type == common_learning_signal_type::tool_failure);
    assert(failure_signal.tool_name == "lookup" && failure_signal.evidence_id == "tool:lookup:lookup");
    assert(failed_tool_run.failures.size() == 1);
    assert(failed_tool_run.failures.front().code == "tool.lookup.not_found");
    assert(failed_tool_run.failures.front().classification == common_agent_failure_class::not_found);
    const auto failed_plan = failure_store.get("turn-1", error);
    assert(failed_plan && failed_plan->observations.size() == 2);
    assert(failed_plan->observations.front().summary.find("tool.lookup.not_found") != std::string::npos);
    assert(failed_plan->observations.front().summary.find("\"failure\"") != std::string::npos);
    const auto rejected_accept = nlohmann::ordered_json::parse(failed_plan->observations.back().summary);
    assert(rejected_accept.value("accepted", true) == false);
    assert(rejected_accept.value("action", std::string{}) == "accept");

    // Resuming a failed plan must reach reflection's bounded repair path. The
    // dependency scheduler has no ready pending step in this state, but that
    // does not mean the plan has no valid continuation.
    common_agent_request failed_tool_resume_request = failure_request;
    failed_tool_resume_request.plan_id = "turn-1";
    const auto failed_tool_resume = failure_runtime.run(failed_tool_resume_request);
    assert(failed_tool_resume.error.find("initial plan dependency scheduling failed") == std::string::npos);
    assert(failed_tool_resume.error.find("unrepaired failed tool step: lookup") != std::string::npos);
    assert(std::any_of(failed_tool_resume.trace.begin(), failed_tool_resume.trace.end(), [](const auto & trace) {
        return trace.detail.find("initial scheduling deferred so reflection can repair") != std::string::npos;
    }));

    common_plan_in_memory_store failed_pending_store;
    assert(failed_pending_store.open("", error));
    failed_then_pending_planner failed_pending_p;
    counting_reflector counting_r;
    common_agent_runtime failed_pending_runtime(
        failed_pending_store, failed_pending_p, e, counting_r, &failing_tool_runtime);
    common_agent_request failed_pending_request = failure_request;
    failed_pending_request.require_tool_execution = true;
    const auto failed_pending_run = failed_pending_runtime.run(failed_pending_request);
    assert(counting_r.calls == 1);
    assert(failed_pending_run.response.empty());
    assert(failed_pending_run.error == "final synthesis is blocked by an unrepaired failed tool step: lookup");

    common_plan_in_memory_store blocked_store;
    assert(blocked_store.open("", error));
    blocked_evidence_planner blocked_planner;
    common_agent_runtime blocked_runtime(blocked_store, blocked_planner, e, r);
    const auto blocked_result = blocked_runtime.run(failure_request);
    assert(blocked_result.response.empty());
    assert(blocked_result.error.find("plan is blocked on unmet dependencies or required evidence") != std::string::npos);
    const auto saved_blocked_plan = blocked_store.get("blocked-evidence-turn", error);
    assert(saved_blocked_plan && saved_blocked_plan->status == common_plan_status::active);
    assert(saved_blocked_plan->steps.front().status == common_plan_step_status::pending);

    common_plan_in_memory_store reflection_failure_store;
    assert(reflection_failure_store.open("", error));
    context_overflow_reflector reflection_failure_reflector;
    common_agent_runtime reflection_failure_runtime(
        reflection_failure_store, failing_p, e, reflection_failure_reflector, &failing_tool_runtime);
    const auto reflection_failure_run = reflection_failure_runtime.run(failure_request);
    assert(reflection_failure_run.response.empty());
    assert(reflection_failure_run.error.find("exceeds the available context size") != std::string::npos);

    common_plan_in_memory_store invalid_args_store;
    assert(invalid_args_store.open("", error));
    invalid_tool_arguments_planner invalid_args_p;
    common_agent_runtime invalid_args_runtime(invalid_args_store, invalid_args_p, e, r, &tool_runtime);
    common_agent_request invalid_args_request = failure_request;
    const auto invalid_args_run = invalid_args_runtime.run(invalid_args_request);
    assert(invalid_args_run.error.empty() && invalid_args_run.response == "draft");
    assert(invalid_args_run.learning_signals.empty());
    assert(invalid_args_run.failures.empty());
    const auto invalid_args_plan = invalid_args_store.get("invalid-tool-arguments", error);
    assert(invalid_args_plan && invalid_args_plan->observations.size() == 1);
    assert(invalid_args_plan->observations.front().summary == "current status");

    common_plan_in_memory_store metadata_store;
    assert(metadata_store.open("", error));
    metadata_reasoning_planner metadata_planner;
    metadata_executor metadata_exec;
    metadata_reflector metadata_reflect;
    common_agent_runtime metadata_runtime(metadata_store, metadata_planner, metadata_exec, metadata_reflect);
    common_agent_request metadata_request = reasoning_request;
    metadata_request.enable_reflection = true;
    metadata_request.max_iterations = 2;
    metadata_request.max_reflection_rounds = 1;
    const auto metadata_result = metadata_runtime.run(metadata_request);
    assert(metadata_result.error.empty() && metadata_result.response == "draft");
    assert(metadata_result.reasoning_decoded_tokens == 7);
    assert(metadata_result.response_decoded_tokens == 11);
    assert(metadata_result.total_decoded_tokens == 18);
    assert(metadata_result.response_generation_status == common_agent_generation_status::completed);
    assert(metadata_result.response_stop_reason == common_agent_generation_stop_reason::eos);
    assert(metadata_result.generation_records.size() == 4);
    assert(metadata_result.generation_records[0].stage == common_agent_generation_stage::planner);
    assert(metadata_result.generation_records[0].decoded_tokens == 5);
    assert(metadata_result.generation_records[1].stage == common_agent_generation_stage::reasoning);
    assert(metadata_result.generation_records[1].decoded_tokens == 7);
    assert(metadata_result.generation_records[2].stage == common_agent_generation_stage::draft);
    assert(metadata_result.generation_records[2].decoded_tokens == 11);
    assert(metadata_result.generation_records[3].stage == common_agent_generation_stage::reflection);
    assert(metadata_result.generation_records[3].decoded_tokens == 3);
    {
        common_plan_in_memory_store guided_store;assert(guided_store.open("",error));
        planner guided_planner;executor guided_executor;reflector guided_reflector;
        common_agent_runtime guided_runtime(guided_store,guided_planner,guided_executor,guided_reflector,&tool_runtime);
        common_agent_request guided;guided.prompt="Inspect evidence";guided.session_id="guided";
        guided.namespace_id="tenant-a";guided.turn_id="guided-turn";
        guided.enable_reflection=true;guided.max_iterations=4;guided.max_reflection_rounds=1;
        common_plan_state method;method.id="library:test:revision:blueprint:method";method.kind=common_plan_kind::blueprint;
        method.goal="Inspect evidence";method.success_criteria="answer";method.procedure_refs={"first","second"};
        guided.blueprint_definition=method;
        for (const auto & item:std::vector<std::pair<std::string,std::string>>{{"second","Second original instruction."},{"first","First original instruction."}}) {
            common_memory_hit hit;hit.memory.id="library:test:revision:procedure:"+item.first;
            hit.memory.kind=common_memory_kind::procedure;hit.memory.summary="Short summary";hit.memory.content=item.second;
            guided.memories.push_back(hit);
        }
        const auto result=guided_runtime.run(guided);assert(result.error.empty());
        for (const auto & prompt:{guided_planner.last_prompt,guided_executor.last_prompt,guided_reflector.last_prompt}) {
            assert(prompt.find("First original instruction.")!=std::string::npos);
            assert(prompt.find("First original instruction.")<prompt.find("Second original instruction."));
        }
        assert(guided_executor.original_prompt=="Inspect evidence");
    }
    return 0;
}
