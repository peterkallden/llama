#include "agent/agent-runtime.h"
#include "agent/context/observation-projection.h"
#include "agent/tooling/registry/tool-registry.h"
#include "plan/plan-in-memory.h"
#include "plan/plan-workflow-state.h"
#include "test-tool-runtime-registry-adapter.h"

#include <cassert>
#include <algorithm>
#include <cstdio>
#include <nlohmann/json.hpp>

class repair_test_runtime final : public test_tool_runtime_registry_adapter {
public:
    explicit repair_test_runtime(const common_tool_registry & registry)
        : test_tool_runtime_registry_adapter(registry) {}

    bool is_available(const std::string & name) const override {
        return name == "lookup";
    }

    common_agent_tool_repair_context make_repair_context(
            const common_agent_tool_call & call,
            const std::string & validation_error) const override {
        return {
            call.name,
            validation_error,
            call.name == "lookup" ? R"({"id":""})" : "",
            {"lookup"},
            {},
            call.arguments_json,
            false,
            "lookup\nargs: id:string\nexample: args:{id:first}",
        };
    }
};

class recording_page_runtime final : public test_tool_runtime_registry_adapter {
public:
    explicit recording_page_runtime(const common_tool_registry & registry)
        : test_tool_runtime_registry_adapter(registry) {}

    common_tool_execution_result execute(const common_agent_tool_call & call) const override {
        page_limits.push_back(call.workflow_page_limit);
        return common_tool_execution_result::success(R"({"ok":true})");
    }

    mutable std::vector<uint8_t> page_limits;
};

class planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "two-rounds";
        proposal.plan.goal = "Use two bounded lookups";
        common_plan_step first{"first", "First lookup", "Get first fact"};
        first.status = common_plan_step_status::active;
        first.selected_tool = "lookup";
        first.tool_call = common_plan_tool_call{"lookup", R"({"id":"first"})"};
        first.required_evidence = {"tool:first:lookup"};
        common_plan_step second{"second", "Second lookup", "Get follow-up fact"};
        second.selected_tool = "lookup";
        second.tool_call = common_plan_tool_call{"lookup", R"({"id":"second"})"};
        second.depends_on = {"first"};
        common_plan_step answer{"answer", "Answer", "Synthesize the verified result"};
        answer.depends_on = {"second"};
        proposal.plan.steps = {first, second, answer};
        proposal.plan.active_step_id = "first";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class one_lookup_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "workflow-continuation";
        proposal.plan.goal = "Continue a selected workflow after evidence arrives";
        proposal.plan.selected_workflow = common_plan_workflow_binding{"workflow://resource/document-analysis", "v1"};
        proposal.plan.workflow_definition = common_plan_workflow_definition{
            "workflow://resource/document-analysis", "v1", "resource", "graph-v1", {},
            {"document.inspect"}, {}, {"context.resource.available"}};
        proposal.plan.route_binding = common_plan_route_binding{
            "route:document-analysis", "document-analysis", "bp-v1",
            "workflow://resource/document-analysis", "v1", "graph-v1", "env-v1", "policy-v1"};
        common_plan_step lookup{"lookup", "Inspect document", "Inspect the selected table"};
        lookup.status = common_plan_step_status::active;
        lookup.selected_tool = "lookup";
        lookup.tool_call = common_plan_tool_call{"lookup", R"({"id":"first"})"};
        common_plan_step answer{"answer", "Answer", "Return the verified result"};
        answer.depends_on = {"lookup"};
        proposal.plan.steps = {lookup, answer};
        proposal.plan.active_step_id = "lookup";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class linked_workflow_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        auto & plan = proposal.plan;
        plan.id = "linked-workflow-terminal-gate";
        plan.goal = "Complete both workflow steps before handing off";
        common_plan_workflow_definition workflow;
        workflow.workflow_ref = "workflow://test/linked-source";
        workflow.workflow_revision = "v1";
        workflow.graph_revision = "graph-v1";
        workflow.start_state = "start";
        workflow.terminal_states = {"done"};
        common_plan_workflow_transition first;
        first.id = "catalog";
        first.from_state = "start";
        first.to_state = "catalogued";
        first.tool_name = "structured-lookup";
        common_plan_workflow_transition last;
        last.id = "finish";
        last.from_state = "catalogued";
        last.to_state = "done";
        last.tool_name = "structured-lookup";
        workflow.transitions = {first, last};
        common_plan_workflow_continuation_link link;
        link.source_transition_id = "finish";
        link.source_terminal_state = "done";
        link.target_workflow_ref = "workflow://test/next";
        link.argument_bindings.push_back({"lookup", "structured-lookup", "/id",
            "/result/host_item_candidates", true, "", "/id"});
        workflow.continuation_links.push_back(link);
        plan.workflow_definition = workflow;
        plan.selected_workflow = common_plan_workflow_binding{workflow.workflow_ref, workflow.workflow_revision};
        plan.route_binding = common_plan_route_binding{
            "route:linked-source", "", "", workflow.workflow_ref,
            workflow.workflow_revision, workflow.graph_revision, "env", "policy"};
        common_plan_step first_step{"catalog-step", "Catalogue", "Read catalogue"};
        first_step.status = common_plan_step_status::active;
        first_step.selected_tool = "structured-lookup";
        first_step.tool_call = common_plan_tool_call{"structured-lookup", R"({"id":"catalog"})"};
        first_step.semantic_alias = "workflow-transition:catalog";
        common_plan_step answer{"answer", "Answer", "Synthesize result"};
        answer.mode = common_plan_step_mode::final_response;
        answer.depends_on = {first_step.id};
        plan.steps = {first_step, answer};
        plan.active_step_id = first_step.id;
        plan.status = common_plan_status::active;
        return proposal;
    }
};

class verified_choice_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "verified-workflow-choice";
        proposal.plan.goal = "Carry a host-validated candidate into the next transition";
        common_plan_step action{"fetch-metadata", "Fetch selected metadata", "Execute the selected code"};
        action.status = common_plan_step_status::active;
        action.selected_tool = "lookup";
        action.tool_call = common_plan_tool_call{"lookup", R"({"id":"DE123"})"};
        action.semantic_alias = "workflow-transition:choose-code=DE123,fetch-metadata";
        proposal.plan.steps = {action};
        proposal.plan.active_step_id = action.id;
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class handled_failure_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        auto & plan = proposal.plan;
        plan.id = "handled-failure-handoff";
        plan.goal = "Continue after an unavailable source";
        common_plan_workflow_definition workflow;
        workflow.workflow_ref = "workflow://test/fetch";
        workflow.workflow_revision = "v1";
        workflow.graph_revision = "v1";
        workflow.start_state = "start";
        workflow.terminal_states = {"unavailable"};
        common_plan_workflow_transition fetch;
        fetch.id = "fetch"; fetch.from_state = "start"; fetch.to_state = "fetched";
        fetch.tool_name = "unavailable-source";
        fetch.failure_terminal_state = "unavailable";
        fetch.handled_http_statuses = {403};
        workflow.transitions = {fetch};
        common_plan_workflow_continuation_link link;
        link.source_transition_id = "fetch"; link.source_terminal_state = "unavailable";
        link.target_workflow_ref = "workflow://test/retry";
        workflow.continuation_links.push_back(link);
        plan.workflow_definition = workflow;
        plan.selected_workflow = common_plan_workflow_binding{workflow.workflow_ref, workflow.workflow_revision};
        plan.route_binding = common_plan_route_binding{"route:fetch", "", "", workflow.workflow_ref,
            workflow.workflow_revision, workflow.graph_revision, "env", "policy"};
        common_plan_step step{"fetch-step", "Fetch", "Fetch source"};
        step.status = common_plan_step_status::active;
        step.selected_tool = "unavailable-source";
        step.tool_call = common_plan_tool_call{"unavailable-source", "{}"};
        step.semantic_alias = "workflow-transition:fetch";
        common_plan_step answer{"answer", "Answer", "Summarize"};
        answer.mode = common_plan_step_mode::final_response;
        answer.depends_on = {step.id};
        plan.steps = {step, answer};
        plan.active_step_id = step.id; plan.status = common_plan_status::active;
        return proposal;
    }
};

class paginated_workflow_planner final : public common_planner {
public:
    common_plan_proposal create_plan(const common_agent_request & request, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = "workflow-page-directive";
        proposal.plan.session_id = request.session_id;
        proposal.plan.goal = request.prompt;
        proposal.plan.selected_workflow = common_plan_workflow_binding{"workflow://test/search", "v1"};
        common_plan_workflow_definition workflow;
        workflow.workflow_ref = "workflow://test/search";
        workflow.workflow_revision = "v1";
        workflow.family = "test";
        workflow.graph_revision = "v1";
        workflow.start_state = "start";
        workflow.terminal_states = {"done"};
        common_plan_workflow_transition transition;
        transition.id = "lookup-page";
        transition.from_state = "start";
        transition.to_state = "done";
        transition.tool_name = "lookup";
        transition.max_pages = 4;
        workflow.transitions.push_back(transition);
        proposal.plan.workflow_definition = workflow;
        common_plan_step lookup{"lookup-step", "Lookup", "Use the bounded workflow collection"};
        lookup.status = common_plan_step_status::active;
        lookup.selected_tool = "lookup";
        lookup.tool_call = common_plan_tool_call{"lookup", R"({"id":"first"})"};
        lookup.semantic_alias = "workflow-transition:lookup-page";
        common_plan_step answer{"answer", "Answer", "Return the result"};
        answer.depends_on = {"lookup-step"};
        proposal.plan.steps = {lookup, answer};
        proposal.plan.active_step_id = "lookup-step";
        proposal.plan.status = common_plan_status::active;
        return proposal;
    }
};

class single_observation_reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state &,
            const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        return result;
    }
};

class executor final : public common_action_executor {
public:
    std::string generate_draft(const common_agent_request &, const common_plan_state & plan, const std::vector<std::string> &, std::string & error) override {
        ++draft_calls;
        error.clear();
        return "observations=" + std::to_string(plan.observations.size());
    }

    size_t draft_calls = 0;
};

class reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state & plan, const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        assert(plan.observations.size() == 2);
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        return result;
    }
};

class reopening_reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state & plan, const std::string &, std::string & error) override {
        error.clear();
        assert(std::count_if(plan.observations.begin(), plan.observations.end(),
            [](const auto & observation) { return observation.source == "lookup"; }) == 2);
        common_reflection_result result;
        result.decision = common_reflection_decision::replan;
        common_plan_operation add;
        add.kind = common_plan_operation_kind::add_step;
        common_plan_step step{"rediscovery", "Rediscover", "Incorrectly restart tool acquisition"};
        step.selected_tool = "lookup";
        step.tool_call = common_plan_tool_call{"lookup", R"({"id":"duplicate"})"};
        add.step = std::move(step);
        result.proposed_plan_operations.push_back(std::move(add));
        return result;
    }
};

int main() {
    {
        using json = nlohmann::ordered_json;
        json receipt = json::object();
        for (int i = 0; i < 30; ++i) receipt["metadata_" + std::to_string(i)] = "nonessential";
        receipt["session_id"] = "debug-issued";
        receipt["state"] = "stopped";
        receipt["stop_generation"] = 2;
        receipt["source_snapshot"] = {{"resource_uri", "agent-resource://resource/snapshot"}, {"manifest_sha256", "sha256:test"}};
        receipt["receipt_uri"] = "agent-resource://resource/receipt";
        receipt["output_resources"] = json::array({{{"uri", "agent-resource://resource/stdout"}}});
        const auto projected = common_agent_project_observation_json(
            json{{"ok", true}, {"result", receipt}}, 0, 3, 8, 2, 192);
        assert(projected["result"]["receipt_uri"] == receipt["receipt_uri"]);
        assert(projected["result"]["source_snapshot"] == receipt["source_snapshot"]);
        assert(projected["result"]["session_id"] == "debug-issued" && projected["result"]["stop_generation"] == 2);
        assert(projected["result"]["output_resources"][0]["uri"] == "agent-resource://resource/stdout");
        const auto minimal = common_agent_project_observation_json(
            json{{"ok", true}, {"result", receipt}}, 0, 2, 8, 1, 96);
        assert(minimal["result"]["receipt_uri"] == receipt["receipt_uri"]);
    }
    {
        using json = nlohmann::ordered_json;
        const json source = {{"candidates", json::array({{
            {"execution_availability", {{"status", "denied"}, {"review_policy", "deny"}, {"detail", {{"nested", true}}}}},
            {"available_adapters", json::array({"cmake", std::string(100, 'x'), "omitted"})},
            {"deep", json::array({{{"nested", true}}})},
            {"mixed", json::array({"first", {{"nested", true}}, "not-shifted"})}
        }})}};
        const auto projected = common_agent_project_observation_json(source, 0, 3, 8, 2, 24);
        const auto & candidate = projected["candidates"][0];
        assert(candidate["execution_availability"]["status"] == "denied");
        assert(candidate["execution_availability"]["review_policy"] == "deny");
        assert(!candidate["execution_availability"].contains("detail"));
        assert(candidate["execution_availability"]["omitted_field_count"] == 1);
        assert(candidate["available_adapters"].size() == 2);
        assert(candidate["available_adapters"][1].get<std::string>().size() == 24);
        assert(candidate["deep"].empty());
        assert(candidate["mixed"] == json::array({"first"}));
    }
    common_plan_in_memory_store store;
    std::string error;
    assert(store.open("", error));
    common_tool_registry registry;
    common_registered_tool tool;
    tool.name = "lookup";
    tool.arguments_schema = R"({"type":"object","additionalProperties":false,"required":["id"],"properties":{"id":{"type":"string"}}})";
    size_t lookup_calls = 0;
    tool.handler = [&lookup_calls](const std::string & input) {
        ++lookup_calls;
        return common_tool_execution_result::success(input.find("second") == std::string::npos ? "first result" : "second result");
    };
    assert(registry.register_tool(std::move(tool), error));
    size_t structured_lookup_calls = 0;
    common_registered_tool structured_tool;
    structured_tool.name = "structured-lookup";
    structured_tool.arguments_schema = R"({"type":"object","additionalProperties":false,"required":["id"],"properties":{"id":{"type":"string"}}})";
    structured_tool.handler = [&structured_lookup_calls](const std::string &) {
        ++structured_lookup_calls;
        const nlohmann::ordered_json payload = {{"ok", true}, {"result", {
            {"found", true}, {"host_item_candidates", nlohmann::ordered_json::array({{{"id", std::string(700, 'x')}}})},
            {"padding", std::string(5000, 'p')}}}};
        return common_tool_execution_result::success(payload.dump());
    };
    assert(registry.register_tool(std::move(structured_tool), error));
    common_registered_tool unavailable_tool;
    unavailable_tool.name = "unavailable-source";
    unavailable_tool.arguments_schema = R"({"type":"object","additionalProperties":false})";
    unavailable_tool.handler = [](const std::string &) {
        auto result = common_tool_execution_result::failure("unavailable", common_tool_failure_class::network,
            false, "Source unavailable", "HTTP 403");
        result.http.status = 403;
        return result;
    };
    assert(registry.register_tool(std::move(unavailable_tool), error));
    planner p; executor e; reflector r;
    test_tool_runtime_registry_adapter tool_runtime(registry);
    common_agent_runtime runtime(store, p, e, r, &tool_runtime);
    common_agent_request request;
    request.prompt = "two rounds";
    request.max_iterations = 2;
    request.max_reflection_rounds = 2;
    request.max_tool_batches = 2;
    const auto result = runtime.run(request);
    assert(result.error.empty());
    assert(result.response == "observations=2");
    auto plan = store.get("two-rounds", error);
    assert(plan && plan->status == common_plan_status::completed && plan->observations.size() == 2 && plan->steps[0].status == common_plan_step_status::completed && plan->steps[1].status == common_plan_step_status::completed && plan->steps[2].status == common_plan_step_status::completed);
    assert(common_plan_tool_execution_closed(*plan));

    common_plan_in_memory_store failure_store;
    assert(failure_store.open("", error));
    handled_failure_planner failure_planner;
    common_agent_runtime failure_runtime(failure_store, failure_planner, e, r, &tool_runtime);
    common_agent_request failure_request;
    failure_request.prompt = "Inspect a candidate source";
    failure_request.max_iterations = 4;
    failure_request.max_tool_batches = 2;
    const auto failure_result = failure_runtime.run(failure_request);
    assert(failure_result.error.empty() && failure_result.workflow_handoff_requested);
    const auto failure_plan = failure_store.get("handled-failure-handoff", error);
    assert(failure_plan && common_plan_workflow_failure_handled(*failure_plan, failure_plan->steps.front()));
    assert(failure_plan->steps.back().status != common_plan_step_status::completed);

    // A choice accepted from a host-bounded candidate list is persisted as
    // structured evidence only after the following tool action succeeds.
    common_plan_in_memory_store choice_store;
    assert(choice_store.open("", error));
    verified_choice_planner choice_planner;
    executor choice_executor;
    single_observation_reflector choice_reflector;
    test_tool_runtime_registry_adapter choice_runtime(registry);
    common_agent_runtime choice_agent_runtime(choice_store, choice_planner,
        choice_executor, choice_reflector, &choice_runtime);
    common_agent_request choice_request;
    choice_request.prompt = "Resolve the selected Eurostat code";
    choice_request.max_iterations = 2;
    choice_request.max_reflection_rounds = 1;
    choice_request.max_tool_batches = 1;
    const auto choice_result = choice_agent_runtime.run(choice_request);
    assert(choice_result.error.empty());
    const auto choice_plan = choice_store.get("verified-workflow-choice", error);
    assert(choice_plan);
    const auto recorded_choice = std::find_if(choice_plan->observations.begin(), choice_plan->observations.end(),
        [](const auto & observation) { return observation.source == "workflow_choice"; });
    assert(recorded_choice != choice_plan->observations.end());
    const auto choice_json = nlohmann::json::parse(recorded_choice->summary);
    assert(choice_json.value("transition_id", std::string{}) == "choose-code");
    assert(choice_json.value("choice", std::string{}) == "DE123");
    assert(recorded_choice->evidence_ids.size() == 1 && recorded_choice->evidence_ids.front().rfind("tool:", 0) == 0);

    // Pagination remains host-owned: only the matching workflow transition
    // attaches its bounded page limit to the provider call.
    common_plan_in_memory_store paginated_store;
    assert(paginated_store.open("", error));
    paginated_workflow_planner paginated_planner;
    executor paginated_executor;
    single_observation_reflector paginated_reflector;
    recording_page_runtime paginated_runtime(registry);
    common_agent_runtime paginated_agent_runtime(paginated_store, paginated_planner,
        paginated_executor, paginated_reflector, &paginated_runtime);
    common_agent_request paginated_request;
    paginated_request.prompt = "search through the bounded generic lookup workflow";
    paginated_request.max_iterations = 2;
    paginated_request.max_reflection_rounds = 2;
    paginated_request.max_tool_batches = 2;
    const auto paginated_result = paginated_agent_runtime.run(paginated_request);
    assert(paginated_result.error.empty());
    assert(paginated_runtime.page_limits == std::vector<uint8_t>{4});

    // A large structured result remains valid JSON when it crosses the
    // model-observation budget.  Raw byte truncation used to make this
    // evidence disappear from the model-facing projection.
    common_registered_tool large_tool;
    large_tool.name = "large";
    large_tool.arguments_schema = R"({"type":"object","additionalProperties":false})";
    large_tool.handler = [](const std::string &) {
        return common_tool_execution_result::success(
            nlohmann::json{{"results", nlohmann::json::array({
                nlohmann::json{{"id", "W1"}, {"display_name", std::string(2048, 'x')}},
                nlohmann::json{{"id", "W2"}, {"display_name", std::string(2048, 'y')}}
            })}}.dump());
    };
    if (!registry.register_tool(std::move(large_tool), error)) return 205;
    class large_result_planner final : public common_planner {
    public:
        common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
            common_plan_proposal proposal;
            proposal.plan.id = "large-result";
            proposal.plan.goal = "Keep a bounded structured result";
            common_plan_step tool_step{"large", "Large result", "Fetch the bounded structured result"};
            tool_step.status = common_plan_step_status::active;
            tool_step.mode = common_plan_step_mode::tool;
            tool_step.selected_tool = "large";
            tool_step.tool_call = common_plan_tool_call{"large", "{}"};
            common_plan_step answer{"answer", "Answer", "Use the bounded result"};
            answer.mode = common_plan_step_mode::final_response;
            answer.depends_on = {"large"};
            proposal.plan.steps = {tool_step, answer};
            proposal.plan.active_step_id = "large";
            proposal.plan.status = common_plan_status::active;
            error.clear();
            return proposal;
        }
    } large_result_plan;
    class accepting_reflector final : public common_reflection_engine {
    public:
        common_reflection_result evaluate(const common_agent_request &, const common_plan_state &,
                const std::string &, std::string & error) override {
            error.clear();
            common_reflection_result result;
            result.decision = common_reflection_decision::accept;
            result.ready_to_answer = true;
            return result;
        }
    } accepting_reflector_instance;
    common_plan_in_memory_store large_result_store;
    if (!large_result_store.open("", error)) return 206;
    executor large_result_executor;
    common_agent_context_budget_config large_result_budgets;
    large_result_budgets.tool_observation_chars = 512;
    common_agent_runtime large_result_runtime(
        large_result_store, large_result_plan, large_result_executor,
        accepting_reflector_instance, &tool_runtime, nullptr, nullptr,
        large_result_budgets);
    common_agent_request large_result_request;
    large_result_request.prompt = "return one bounded result";
    large_result_request.max_iterations = 1;
    large_result_request.max_reflection_rounds = 1;
    large_result_request.max_tool_batches = 1;
    const auto large_runtime_result = large_result_runtime.run(large_result_request);
    if (!large_runtime_result.error.empty()) {
        std::fprintf(stderr, "large-result runtime error: %s\n", large_runtime_result.error.c_str());
        return 201;
    }
    const auto large_result = large_result_store.get("large-result", error);
    if (!large_result || large_result->observations.size() != 1) return 202;
    const auto bounded_observation = nlohmann::json::parse(large_result->observations.front().summary, nullptr, false);
    if (bounded_observation.is_discarded()) return 203;
    if (bounded_observation.value("result_truncated", false)) return 204;
    const auto & retained_result = bounded_observation.contains("result") ? bounded_observation.at("result") : bounded_observation;
    if (retained_result.at("results").at(0).at("display_name") != std::string(2048, 'x')) return 207;

    common_plan_in_memory_store continuation_store;
    assert(continuation_store.open("", error));
    one_lookup_planner continuation_plan;
    executor continuation_executor;
    common_agent_runtime continuation_runtime(
        continuation_store, continuation_plan, continuation_executor, r, &tool_runtime);
    common_agent_request continuation_request;
    continuation_request.prompt = "continue the document analysis";
    continuation_request.max_iterations = 2;
    continuation_request.max_reflection_rounds = 1;
    continuation_request.max_tool_batches = 2;
    size_t continuation_calls = 0;
    continuation_request.workflow_continuation = [&continuation_calls](
            const common_plan_state &, const std::string & completed_step_id,
            const common_plan_observation &, std::vector<common_plan_step> & steps,
            std::string & continuation_error) {
        continuation_error.clear();
        ++continuation_calls;
        if (completed_step_id == "lookup") {
            common_plan_step step{"aggregate", "Aggregate table", "Run the host-bound aggregate"};
            step.selected_tool = "lookup";
            step.tool_call = common_plan_tool_call{"lookup", R"({"id":"second"})"};
            steps.push_back(std::move(step));
        }
        return true;
    };
    const auto continuation_result = continuation_runtime.run(continuation_request);
    assert(continuation_result.error.empty());
    assert(continuation_calls == 2);
    const auto continued_plan = continuation_store.get("workflow-continuation", error);
    assert(continued_plan && continued_plan->status == common_plan_status::completed);
    assert(continued_plan->steps.size() == 3);
    assert(continued_plan->steps[1].id == "answer" &&
        continued_plan->steps[1].status == common_plan_step_status::completed &&
        std::find(continued_plan->steps[1].depends_on.begin(),
            continued_plan->steps[1].depends_on.end(), "aggregate") !=
            continued_plan->steps[1].depends_on.end());
    assert(continued_plan->steps[2].id == "aggregate" &&
        continued_plan->steps[2].status == common_plan_step_status::completed &&
        continued_plan->steps[2].depends_on == std::vector<std::string>{"lookup"});

    // A declared route link must not interrupt an intermediate successful
    // tool result. The linked workflow handoff becomes eligible only after
    // the source graph reaches its declared terminal state.
    common_plan_in_memory_store linked_store;
    assert(linked_store.open("", error));
    linked_workflow_planner linked_planner;
    executor linked_executor;
    single_observation_reflector linked_reflector;
    test_tool_runtime_registry_adapter linked_runtime(registry);
    common_agent_runtime linked_agent_runtime(linked_store, linked_planner,
        linked_executor, linked_reflector, &linked_runtime);
    common_agent_request linked_request;
    linked_request.prompt = "Follow the source workflow before its handoff";
    linked_request.max_iterations = 3;
    linked_request.max_reflection_rounds = 1;
    linked_request.max_tool_batches = 3;
    size_t linked_continuations = 0;
    linked_request.workflow_continuation = [&linked_continuations](
            const common_plan_state &, const std::string & completed_step_id,
            const common_plan_observation &, std::vector<common_plan_step> & steps,
            std::string & continuation_error) {
        continuation_error.clear();
        ++linked_continuations;
        if (completed_step_id == "catalog-step") {
            common_plan_step step{"finish-step", "Finish", "Complete metadata lookup"};
            step.selected_tool = "structured-lookup";
            step.tool_call = common_plan_tool_call{"structured-lookup", R"({"id":"finish"})"};
            step.semantic_alias = "workflow-transition:finish";
            steps.push_back(std::move(step));
        }
        return true;
    };
    const auto linked_result = linked_agent_runtime.run(linked_request);
    if (!linked_result.error.empty()) {
        std::fprintf(stderr, "linked workflow runtime error: %s\n", linked_result.error.c_str());
        return 205;
    }
    assert(linked_result.workflow_handoff_requested);
    assert(linked_continuations == 2);
    assert(structured_lookup_calls == 2);
    const auto linked_plan = linked_store.get("linked-workflow-terminal-gate", error);
    assert(linked_plan && linked_plan->steps.size() == 3);
    assert(linked_plan->steps[0].status == common_plan_step_status::completed);
    assert(linked_plan->steps[2].status == common_plan_step_status::completed);
    const auto retained = common_plan_workflow_observation(*linked_plan, "finish", false);
    assert(retained);
    const auto retained_payload = nlohmann::ordered_json::parse(retained->summary);
    assert(retained_payload["result"]["host_item_candidates"][0]["id"].get<std::string>() == std::string(700, 'x'));
    assert(!retained_payload.value("result_truncated", false));

    // A caller that requires tool execution must never receive a plain draft
    // when the runtime has no tool budget left to execute the planned step.
    common_plan_in_memory_store required_store;
    assert(required_store.open("", error));
    common_agent_runtime required_runtime(required_store, p, e, r, &tool_runtime);
    common_agent_request required_request;
    required_request.prompt = "tool execution is required";
    required_request.max_iterations = 1;
    required_request.max_reflection_rounds = 0;
    required_request.max_tool_batches = 0;
    required_request.require_tool_execution = true;
    const auto required_result = required_runtime.run(required_request);
    assert(!required_result.error.empty());
    assert(required_result.error.find("required tool execution") != std::string::npos);
    assert(required_result.response.empty());

    common_plan_in_memory_store deferred_store;
    assert(deferred_store.open("", error));
    common_agent_runtime deferred_runtime(deferred_store, p, e, r, &tool_runtime);
    required_request.max_tool_batches = 1;
    const auto deferred_result = deferred_runtime.run(required_request);
    assert(deferred_result.error.empty());
    assert(deferred_result.limit_reached);
    assert(deferred_result.response.empty());

    common_plan_in_memory_store closed_store;
    assert(closed_store.open("", error));
    reopening_reflector reopening;
    common_agent_runtime closed_runtime(closed_store, p, e, reopening, &tool_runtime);
    common_agent_request closed_request;
    closed_request.prompt = "two rounds with an active plan";
    closed_request.max_iterations = 2;
    closed_request.max_reflection_rounds = 2;
    closed_request.max_tool_batches = 2;
    const size_t calls_before_replan = lookup_calls;
    const auto closed_result = closed_runtime.run(closed_request);
    assert(!closed_result.error.empty());
    assert(closed_result.response.empty());
    auto closed_plan = closed_store.get("two-rounds", error);
    assert(closed_plan && closed_plan->status == common_plan_status::active);
    assert(!common_plan_tool_execution_closed(*closed_plan));
    assert(closed_result.limit_reached);
    assert(closed_result.error.find("budget-limited partial answer did not pass final review") == 0);
    assert(closed_result.error.find("; action=") != std::string::npos);
    assert(closed_result.error.find("; task_outcome=") != std::string::npos);
    assert(closed_result.error.find("; guidance=") != std::string::npos);
    // The exhausted turn cannot admit a newly proposed tool call. Keep the
    // original plan resumable rather than persisting over-budget work.
    assert(closed_plan->steps.size() == 3);
    assert(closed_plan->steps.back().id == "answer");
    assert(closed_plan->steps.back().status != common_plan_step_status::completed);
    assert(lookup_calls == calls_before_replan + 2);

    class repair_planner final : public common_planner {
    public:
        explicit repair_planner(std::string id, std::string tool_name, std::string args)
            : id(std::move(id)), tool_name(std::move(tool_name)), args(std::move(args)) {}
        common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
            common_plan_proposal proposal;
            proposal.plan.id = id;
            proposal.plan.goal = "Repair one tool call";
            common_plan_step step{"repair", "Repair tool call", "Use the registered tool"};
            step.status = common_plan_step_status::active;
            step.selected_tool = tool_name;
            step.tool_call = common_plan_tool_call{tool_name, args};
            common_plan_step answer{"answer", "Answer", "Return a bounded result"};
            answer.mode = common_plan_step_mode::final_response;
            answer.depends_on = {"repair"};
            proposal.plan.steps = {step, answer};
            if (args.find("$from_step")!=std::string::npos) {
                common_plan_step seed{"seed","Saved result","Completed predecessor result"};
                seed.status=common_plan_step_status::completed;
                seed.tool_call=common_plan_tool_call{"lookup",R"({"id":"status"})"};
                proposal.plan.steps.insert(proposal.plan.steps.begin(),seed);
                proposal.plan.observations.push_back({"tool:seed:lookup","lookup",R"({"ok":true,"result":{"id":"status"}})",1.0f});
                proposal.plan.steps[1].depends_on={"seed"};
            }
            proposal.plan.active_step_id = step.id;
            proposal.plan.status = common_plan_status::active;
            error.clear();
            return proposal;
        }
    private:
        std::string id;
        std::string tool_name;
        std::string args;
    };

    class repair_reflector final : public common_reflection_engine {
    public:
        explicit repair_reflector(std::string expected) : expected(std::move(expected)) {}
        common_reflection_result evaluate(const common_agent_request &, const common_plan_state & plan, const std::string &, std::string & error) override {
            assert(!plan.observations.empty());
            const auto & observation = plan.observations.back().summary;
            assert(observation.find("repair_context") != std::string::npos);
            assert(observation.find("lookup\\nargs: id:string") != std::string::npos);
            assert(observation.find(expected) != std::string::npos);
            common_reflection_result result;
            result.decision = common_reflection_decision::accept;
            result.ready_to_answer = true;
            error.clear();
            return result;
        }
    private:
        std::string expected;
    };

    const auto run_repair_case = [&](common_agent_thinking_mode mode, const std::string & id, const std::string & tool_name, const std::string & args, const std::string & expected) {
        common_plan_in_memory_store repair_store;
        assert(repair_store.open("", error));
        repair_planner repair_plan(id, tool_name, args);
        executor repair_executor;
        repair_reflector repair_reflector_instance(expected);
        repair_test_runtime repair_tools(registry);
        common_agent_runtime repair_runtime(repair_store, repair_plan, repair_executor, repair_reflector_instance, &repair_tools);
        common_agent_request repair_request;
        repair_request.prompt = "repair tool call";
        repair_request.deliberation_policy = make_common_agent_deliberation_policy(mode);
        repair_request.max_iterations = 1;
        repair_request.max_reflection_rounds = 1;
        repair_request.max_tool_batches = 1;
        const size_t calls_before_repair=lookup_calls;
        const auto repair_result = repair_runtime.run(repair_request);
        if (id=="repair-binding") assert(lookup_calls==calls_before_repair);
        // An accepting reflector without a repair operation must not allow a
        // final response to hide the failed tool-backed step.
        assert(!repair_result.error.empty());
        assert(repair_result.error.find("unrepaired failed tool step") != std::string::npos);
        bool repair_event = false;
        bool repair_arguments_trace = false;
        bool blocked_final_response = false;
        for (const auto & event : repair_result.events) repair_event = repair_event || event.type == common_agent_event_type::tool_repair_context_created;
        for (const auto & trace : repair_result.trace) {
            repair_arguments_trace = repair_arguments_trace || trace.detail.find("model_args=") != std::string::npos;
            blocked_final_response = blocked_final_response || trace.detail.find("final response blocked until failed tool step is repaired and rerun") != std::string::npos;
            if (args.find("secret") != std::string::npos && trace.detail.find("model_args=") != std::string::npos) {
                assert(trace.detail.find("<redacted>") != std::string::npos);
                assert(trace.detail.find("do-not-log") == std::string::npos);
            }
        }
        assert(repair_event);
        assert(blocked_final_response);
        if (args.find("secret") != std::string::npos) assert(repair_arguments_trace);
    };

    run_repair_case(common_agent_thinking_mode::reflective, "repair-binding", "lookup",
        R"({"id":{"$from_step":"seed","$json_pointer":"/missing"}})", "available fields");

    // The same runtime repair path is available to every thinking mode.
    run_repair_case(common_agent_thinking_mode::reflective, "repair-reflective", "lookup", R"({"wrong":true})", "\"id\":\"\"");
    run_repair_case(common_agent_thinking_mode::deliberate, "repair-deliberate", "lookup", R"({"wrong":true})", "\"id\":\"\"");
    run_repair_case(common_agent_thinking_mode::reflective, "repair-redaction", "lookup", R"({"token":"do-not-log","wrong":true})", "\"id\":\"\"");
    run_repair_case(common_agent_thinking_mode::reflective, "repair-unavailable", "missing", R"({})", "\"lookup\"");

    class retrying_repair_reflector final : public common_reflection_engine {
    public:
        common_reflection_result evaluate(
                const common_agent_request &, const common_plan_state & plan,
                const std::string &, std::string & error) override {
            common_reflection_result result;
            const auto failed = std::find_if(plan.steps.begin(), plan.steps.end(), [](const common_plan_step & step) {
                return step.id == "repair" && step.status == common_plan_step_status::failed;
            });
            if (failed != plan.steps.end()) {
                common_plan_operation replace;
                replace.kind = common_plan_operation_kind::replace_step;
                replace.step_id = "repair";
                common_plan_step corrected{"repair", "Repair tool call", "Retry with host-required arguments"};
                corrected.selected_tool = "lookup";
                corrected.tool_call = common_plan_tool_call{"lookup", R"({"id":"repaired"})"};
                corrected.mode = common_plan_step_mode::tool;
                replace.step = std::move(corrected);
                result.proposed_plan_operations.push_back(std::move(replace));
                result.decision = common_reflection_decision::revise;
            } else {
                result.decision = common_reflection_decision::accept;
                result.ready_to_answer = true;
            }
            error.clear();
            return result;
        }
    } retrying_repair_reflector_instance;
    common_plan_in_memory_store retry_repair_store;
    assert(retry_repair_store.open("", error));
    repair_planner retry_repair_plan("repair-retryable-validation", "lookup", R"({"wrong":true})");
    executor retry_repair_executor;
    repair_test_runtime retry_repair_tools(registry);
    common_agent_runtime retry_repair_runtime(
        retry_repair_store, retry_repair_plan, retry_repair_executor,
        retrying_repair_reflector_instance, &retry_repair_tools);
    common_agent_request retry_repair_request;
    retry_repair_request.prompt = "repair retryable validation failure";
    retry_repair_request.deliberation_policy = make_common_agent_deliberation_policy(common_agent_thinking_mode::reflective);
    retry_repair_request.max_iterations = 3;
    retry_repair_request.max_reflection_rounds = 2;
    retry_repair_request.max_tool_batches = 2;
    const auto retry_repair_result = retry_repair_runtime.run(retry_repair_request);
    assert(retry_repair_result.error.empty());
    auto retry_repair_plan_result = retry_repair_store.get("repair-retryable-validation", error);
    assert(retry_repair_plan_result && retry_repair_plan_result->status == common_plan_status::completed);
    assert(retry_repair_plan_result->steps[0].status == common_plan_step_status::completed);
    assert(std::count_if(retry_repair_plan_result->observations.begin(),
        retry_repair_plan_result->observations.end(), [](const auto & observation) {
            return observation.source == "lookup";
        }) == 2);
    // The failed attempt is repaired before the first user-facing draft.
    // Without the runtime repair gate this case would draft once while the
    // failed step is unresolved and once again after the retry.
    assert(retry_repair_executor.draft_calls == 1);

    class wrong_identity_repair_reflector final : public common_reflection_engine {
    public:
        common_reflection_result evaluate(
                const common_agent_request &, const common_plan_state & plan,
                const std::string &, std::string & error) override {
            common_reflection_result result;
            const auto failed = std::find_if(plan.steps.begin(), plan.steps.end(), [](const common_plan_step & step) {
                return step.id == "repair" && step.status == common_plan_step_status::failed;
            });
            if (failed != plan.steps.end()) {
                common_plan_operation replace;
                replace.kind = common_plan_operation_kind::replace_step;
                replace.step_id = "not-the-failed-step";
                common_plan_step wrong{"not-the-failed-step", "Wrong repair", "Must not replace another step"};
                wrong.selected_tool = "lookup";
                wrong.tool_call = common_plan_tool_call{"lookup", R"({"id":"repaired"})"};
                wrong.mode = common_plan_step_mode::tool;
                replace.step = std::move(wrong);
                result.proposed_plan_operations.push_back(std::move(replace));
                result.decision = common_reflection_decision::revise;
            } else {
                result.decision = common_reflection_decision::accept;
                result.ready_to_answer = true;
            }
            error.clear();
            return result;
        }
    } wrong_identity_reflector;
    common_plan_in_memory_store wrong_identity_store;
    assert(wrong_identity_store.open("", error));
    repair_planner wrong_identity_plan("repair-wrong-identity", "lookup", R"({"wrong":true})");
    executor wrong_identity_executor;
    repair_test_runtime wrong_identity_tools(registry);
    common_agent_runtime wrong_identity_runtime(
        wrong_identity_store, wrong_identity_plan, wrong_identity_executor,
        wrong_identity_reflector, &wrong_identity_tools);
    common_agent_request wrong_identity_request;
    wrong_identity_request.prompt = "reject repair for another step";
    wrong_identity_request.deliberation_policy = make_common_agent_deliberation_policy(common_agent_thinking_mode::reflective);
    wrong_identity_request.max_iterations = 2;
    wrong_identity_request.max_reflection_rounds = 1;
    wrong_identity_request.max_tool_batches = 1;
    const auto wrong_identity_result = wrong_identity_runtime.run(wrong_identity_request);
    assert(!wrong_identity_result.error.empty());
    assert(wrong_identity_result.response.empty());
    const auto wrong_identity_saved = wrong_identity_store.get("repair-wrong-identity", error);
    assert(wrong_identity_saved);
    assert(std::any_of(wrong_identity_saved->steps.begin(), wrong_identity_saved->steps.end(),
        [](const auto & step) { return step.id == "repair" && step.status == common_plan_step_status::failed; }));
    assert(std::none_of(wrong_identity_saved->steps.begin(), wrong_identity_saved->steps.end(),
        [](const auto & step) { return step.id == "not-the-failed-step"; }));

    common_registered_tool write_tool;
    write_tool.name = "write_tool";
    write_tool.executor_id = "test.write";
    write_tool.read_only = false;
    write_tool.arguments_schema = R"({"type":"object","required":["value"],"properties":{"value":{"type":"string"}}})";
    write_tool.handler = [](const std::string &) { return common_tool_execution_result::success("must not run"); };
    assert(registry.register_tool(std::move(write_tool), error));
    class policy_reflector final : public common_reflection_engine {
    public:
        common_reflection_result evaluate(const common_agent_request &, const common_plan_state &, const std::string &, std::string & error) override {
            error.clear();
            common_reflection_result result;
            result.decision = common_reflection_decision::revise;
            common_plan_operation add;
            add.kind = common_plan_operation_kind::add_step;
            common_plan_step step{"write", "Write", "Attempt a policy-denied write"};
            step.selected_tool = "write_tool";
            step.tool_call = common_plan_tool_call{"write_tool", R"({"value":"blocked"})"};
            add.step = std::move(step);
            result.proposed_plan_operations.push_back(std::move(add));
            return result;
        }
    } reflector;
    common_plan_in_memory_store policy_store;
    assert(policy_store.open("", error));
    repair_planner policy_planner("policy-reflection", "lookup", R"({"id":"first"})");
    executor policy_executor;
    repair_test_runtime policy_tools(registry);
    common_agent_runtime policy_runtime(policy_store, policy_planner, policy_executor, reflector, &policy_tools);
    common_agent_request policy_request;
    policy_request.prompt = "reject policy-denied reflection repair";
    policy_request.max_iterations = 2;
    policy_request.max_reflection_rounds = 1;
    policy_request.max_tool_batches = 1;
    const auto policy_result = policy_runtime.run(policy_request);
    assert(!policy_result.error.empty() && policy_result.error.find("not allowed") != std::string::npos);
    bool saw_policy_failure = false;
    for (const auto & trace : policy_result.trace) {
        saw_policy_failure = saw_policy_failure ||
            (trace.stage == common_runtime_trace_stage::reflection &&
             trace.kind == common_runtime_trace_kind::failed &&
             trace.detail.find("write_tool") != std::string::npos);
    }
    assert(saw_policy_failure);

    // A dependent step may arrive already active in a restored/model-authored
    // plan.  The runtime must defer it before execution, repair the failed
    // producer, and only then execute the dependent step.
    class dependency_repair_planner final : public common_planner {
    public:
        common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
            common_plan_proposal proposal;
            proposal.plan.id = "dependency-repair";
            proposal.plan.goal = "Repair the producer before its dependent lookup";
            common_plan_step producer{"producer", "Producer lookup", "Fetch the source record"};
            producer.status = common_plan_step_status::active;
            producer.selected_tool = "lookup";
            producer.tool_call = common_plan_tool_call{"lookup", R"({"wrong":true})"};
            common_plan_step consumer{"consumer", "Consumer lookup", "Use the source record"};
            consumer.status = common_plan_step_status::active;
            consumer.selected_tool = "lookup";
            consumer.tool_call = common_plan_tool_call{"lookup", R"({"id":"second"})"};
            consumer.depends_on = {"producer"};
            common_plan_step answer{"answer", "Answer", "Return the verified result"};
            answer.mode = common_plan_step_mode::final_response;
            answer.depends_on = {"consumer"};
            proposal.plan.steps = {producer, consumer, answer};
            proposal.plan.active_step_id = "producer";
            proposal.plan.status = common_plan_status::active;
            error.clear();
            return proposal;
        }
    } dependency_repair_plan;

    class dependency_repair_reflector final : public common_reflection_engine {
    public:
        common_reflection_result evaluate(
                const common_agent_request &, const common_plan_state & plan,
                const std::string &, std::string & error) override {
            common_reflection_result result;
            const auto failed = std::find_if(plan.steps.begin(), plan.steps.end(), [](const common_plan_step & step) {
                return step.id == "producer" && step.status == common_plan_step_status::failed;
            });
            if (failed != plan.steps.end()) {
                const auto consumer = std::find_if(plan.steps.begin(), plan.steps.end(), [](const common_plan_step & step) {
                    return step.id == "consumer";
                });
                assert(consumer != plan.steps.end());
                assert(consumer->status == common_plan_step_status::pending);
                const bool saw_consumer_observation = std::any_of(plan.observations.begin(), plan.observations.end(), [](const common_plan_observation & observation) {
                    return observation.source == "lookup" && observation.summary.find("second result") != std::string::npos;
                });
                assert(!saw_consumer_observation);
                common_plan_operation replace;
                replace.kind = common_plan_operation_kind::replace_step;
                replace.step_id = "producer";
                common_plan_step corrected{"producer", "Producer lookup", "Fetch the source record"};
                corrected.selected_tool = "lookup";
                corrected.tool_call = common_plan_tool_call{"lookup", R"({"id":"first"})"};
                replace.step = std::move(corrected);
                result.proposed_plan_operations.push_back(std::move(replace));
                result.decision = common_reflection_decision::revise;
            } else {
                result.decision = common_reflection_decision::accept;
                result.ready_to_answer = true;
            }
            error.clear();
            return result;
        }
    } dependency_repair_reflection;

    common_plan_in_memory_store dependency_store;
    assert(dependency_store.open("", error));
    executor dependency_executor;
    repair_test_runtime dependency_tools(registry);
    common_agent_runtime dependency_runtime(
        dependency_store, dependency_repair_plan, dependency_executor,
        dependency_repair_reflection, &dependency_tools);
    common_agent_request dependency_request;
    dependency_request.prompt = "repair producer before dependent tool";
    dependency_request.deliberation_policy = make_common_agent_deliberation_policy(common_agent_thinking_mode::reflective);
    dependency_request.max_iterations = 3;
    dependency_request.max_reflection_rounds = 2;
    dependency_request.max_tool_batches = 3;
    const auto dependency_result = dependency_runtime.run(dependency_request);
    assert(dependency_result.error.empty());
    assert(!dependency_result.response.empty());
    auto dependency_plan_result = dependency_store.get("dependency-repair", error);
    assert(dependency_plan_result && dependency_plan_result->status == common_plan_status::completed);
    assert(std::count_if(dependency_plan_result->observations.begin(),
        dependency_plan_result->observations.end(), [](const auto & observation) {
            return observation.source == "lookup";
        }) == 3);
    assert(dependency_plan_result->steps[0].status == common_plan_step_status::completed);
    assert(dependency_plan_result->steps[1].status == common_plan_step_status::completed);
    assert(dependency_plan_result->steps[2].status == common_plan_step_status::completed);
    bool saw_dependency_gate = false;
    for (const auto & trace : dependency_result.trace) {
        saw_dependency_gate = saw_dependency_gate ||
            (trace.stage == common_runtime_trace_stage::step &&
             trace.detail.find("dependency gate deferred active step") != std::string::npos);
    }
    assert(saw_dependency_gate);
    return 0;
}
