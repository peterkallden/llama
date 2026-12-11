#include "agent/agent-runtime.h"
#include "agent/adaptation/adaptation-observer.h"
#include "agent/tooling/registry/tool-registry.h"
#include "plan/plan-in-memory.h"
#include "test-tool-runtime-registry-adapter.h"

#include <algorithm>
#include <cassert>
#include <cstdio>

class planner final : public common_planner {
public:
    explicit planner(bool optional = false) : optional_(optional) {}
    common_plan_proposal create_plan(const common_agent_request &, std::string & error) override {
        error.clear();
        common_plan_proposal proposal;
        proposal.plan.id = optional_ ? "optional-tool-failure" : "tool-failure";
        proposal.plan.status = common_plan_status::active;
        common_plan_step fetch{"fetch", "Fetch", "Fetch an unavailable resource"};
        fetch.status = common_plan_step_status::active;
        fetch.optional = optional_;
        fetch.selected_tool = "failing_lookup";
        fetch.tool_call = common_plan_tool_call{"failing_lookup", R"({"id":"missing"})"};
        common_plan_step answer{"answer", "Answer", "Report the failed evidence honestly"};
        answer.depends_on = {"fetch"};
        proposal.plan.steps = {fetch, answer};
        proposal.plan.active_step_id = "fetch";
        return proposal;
    }
private:
    bool optional_;
};

class executor final : public common_action_executor {
public:
    std::string generate_draft(const common_agent_request &, const common_plan_state & plan, const std::vector<std::string> &, std::string & error) override {
        assert(plan.steps[0].status == common_plan_step_status::failed);
        assert(plan.observations.size() == 1);
        error.clear();
        return "The lookup failed; no result was claimed.";
    }
};

class reflector final : public common_reflection_engine {
public:
    common_reflection_result evaluate(const common_agent_request &, const common_plan_state &, const std::string &, std::string & error) override {
        error.clear();
        common_reflection_result result;
        result.decision = common_reflection_decision::accept;
        result.ready_to_answer = true;
        return result;
    }
};

class adaptation_observer final : public common_agent_adaptation_observer {
public:
    bool called = false;
    bool observe(const common_agent_request &, const common_plan_state & plan,
            const common_agent_result & result, std::string & error) override {
        called = true;
        assert(plan.id == "tool-failure");
        assert(!result.learning_signals.empty());
        error.clear();
        return true;
    }
};

int main() {
    std::string error;
    common_plan_in_memory_store store;
    assert(store.open("", error));
    common_tool_registry registry;
    common_registered_tool tool;
    tool.name = "failing_lookup";
    tool.arguments_schema = R"({"type":"object","additionalProperties":false,"required":["id"],"properties":{"id":{"type":"string"}}})";
    tool.handler = [](const std::string &) {
        auto result = common_tool_execution_result::failure("tool.lookup.temporary_network_failure", common_tool_failure_class::network, true,
            "Lookup failed because the network is temporarily unavailable.", "temporary network failure");
        result.output = R"({"receipt_uri":"agent-resource://resource/failed-receipt","status":"failed","ok":true})";
        return result;
    };
    assert(registry.register_tool(std::move(tool), error));
    planner p; executor e; reflector r;
    test_tool_runtime_registry_adapter tool_runtime(registry);
    adaptation_observer adaptation;
    common_agent_runtime runtime(store, p, e, r, &tool_runtime);
    runtime.set_adaptation_observer(&adaptation);
    common_agent_request request;
    request.prompt = "fetch";
    request.max_tool_batches = 1;
    const auto result = runtime.run(request);
    assert(result.response.empty());
    if (result.error != "final synthesis is blocked by an unrepaired failed tool step: fetch")
        std::fprintf(stderr, "Unexpected failure result: %s\n", result.error.c_str());
    assert(result.error == "final synthesis is blocked by an unrepaired failed tool step: fetch");
    assert(adaptation.called);
    const auto plan = store.get("tool-failure", error);
    assert(plan && plan->steps[0].status == common_plan_step_status::failed);
    const auto failure = std::find_if(plan->observations.begin(), plan->observations.end(), [](const auto & observation) {
        return observation.source == "failing_lookup";
    });
    assert(failure != plan->observations.end());
    const auto failure_observation = nlohmann::ordered_json::parse(failure->summary, nullptr, false);
    assert(failure_observation.is_object() && failure_observation.contains("failure") &&
        failure_observation["failure"].value("safe_summary", std::string{}).find("temporarily unavailable") != std::string::npos);

    assert(failure_observation["result"]["receipt_uri"] == "agent-resource://resource/failed-receipt");
    assert(failure_observation.contains("failure") && !failure_observation.contains("ok"));

    common_plan_in_memory_store optional_store;
    assert(optional_store.open("", error));
    planner optional_p(true);
    common_agent_runtime optional_runtime(optional_store, optional_p, e, r, &tool_runtime);
    const auto optional_result = optional_runtime.run(request);
    assert(optional_result.error.empty());
    assert(optional_result.response == "The lookup failed; no result was claimed.");
    const auto optional_plan = optional_store.get("optional-tool-failure", error);
    assert(optional_plan && optional_plan->steps[0].optional &&
        optional_plan->steps[0].status == common_plan_step_status::failed);
    return 0;
}
