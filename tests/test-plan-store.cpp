#include "plan/plan-in-memory.h"
#include <cassert>
#include "plan/plan-workflow-state.h"

static common_plan_operation op(common_plan_operation_kind kind, const common_plan_state & plan, const std::string & step = {}) { common_plan_operation out; out.kind = kind; out.plan_id = plan.id; out.expected_version = plan.version; if (!step.empty()) out.step_id = step; out.reason_summary = "unit test"; return out; }
int main() {
    common_plan_in_memory_store store; std::string error; assert(store.open("", error));

    // Chunk evidence has its own bounded host-only capacity and does not
    // consume the ordinary observation budget needed by the task plan.
    common_plan_policy_config small_limits;
    small_limits.max_observations = 1;
    small_limits.max_resource_chunk_observations = 2;
    common_plan_policy chunk_policy(small_limits);
    common_plan_state budget_plan; budget_plan.id = "chunk-budget";
    common_plan_operation forged_outcome;
    forged_outcome.kind = common_plan_operation_kind::record_observation;
    forged_outcome.plan_id = budget_plan.id;
    forged_outcome.expected_version = budget_plan.version;
    forged_outcome.observation = common_plan_observation{"attempt", "workflow_handled_failure", "{}"};
    assert(!chunk_policy.validate(budget_plan, forged_outcome).allowed);
    forged_outcome.observation->source = "workflow_terminal_choice";
    assert(!chunk_policy.validate(budget_plan, forged_outcome).allowed);
    common_plan_operation chunk_op;
    chunk_op.kind = common_plan_operation_kind::record_observation;
    chunk_op.plan_id = budget_plan.id;
    chunk_op.expected_version = budget_plan.version;
    chunk_op.observation = common_plan_observation{"c0", "resource_chunk", "chunk"};
    assert(!chunk_policy.validate(budget_plan, chunk_op).allowed);
    chunk_op.host_authorized = true;
    assert(chunk_policy.validate(budget_plan, chunk_op).allowed);
    budget_plan.observations.push_back(*chunk_op.observation);
    budget_plan.observations.push_back(*chunk_op.observation);
    assert(!chunk_policy.validate(budget_plan, chunk_op).allowed);
    chunk_op.observation = common_plan_observation{"other", "tool", "result"};
    assert(chunk_policy.validate(budget_plan, chunk_op).allowed);
    budget_plan.observations.push_back(*chunk_op.observation);
    assert(!chunk_policy.validate(budget_plan, chunk_op).allowed);

    // Initial state is subject to the same evidence invariant as later
    // operations: a materializer cannot claim a tool ran merely by setting
    // the step status before the plan is stored.
    common_plan_state forged_initial;
    forged_initial.id = "forged-initial-tool";
    forged_initial.status = common_plan_status::active;
    common_plan_step forged_step{"tool", "Tool", "Run the tool"};
    forged_step.status = common_plan_step_status::completed;
    forged_step.mode = common_plan_step_mode::tool;
    forged_step.tool_call = common_plan_tool_call{"lookup", "{}"};
    forged_initial.steps.push_back(forged_step);
    assert(!store.create(forged_initial, error));
    assert(error == "initial completed tool step requires its verified tool observation");

    common_plan_state plan; plan.id = "plan-1"; plan.goal = "test"; plan.status = common_plan_status::proposed; assert(store.create(plan, error));
    auto add_first = op(common_plan_operation_kind::add_step, plan); common_plan_step first; first.id = "first"; first.title = "First"; first.required_evidence = {"memory:one"}; add_first.step = first; assert(store.apply(add_first, plan, error));
    auto activate = op(common_plan_operation_kind::activate_step, plan, "first"); assert(store.apply(activate, plan, error));
    auto complete_missing = op(common_plan_operation_kind::complete_step, plan, "first"); assert(!store.apply(complete_missing, plan, error));
    auto complete = op(common_plan_operation_kind::complete_step, plan, "first"); complete.evidence_ids = {"memory:one"}; assert(store.apply(complete, plan, error));
    auto done = op(common_plan_operation_kind::complete_plan, plan); assert(store.apply(done, plan, error)); assert(plan.status == common_plan_status::completed);
    auto events = store.history("plan-1", error); assert(events.size() == 5); assert(!events[2].accepted); assert(events.back().new_version == plan.version);
    auto stale = op(common_plan_operation_kind::fail_plan, plan); stale.expected_version = 0; assert(!store.apply(stale, plan, error));

    common_plan_state tool_evidence; tool_evidence.id = "tool-evidence"; tool_evidence.goal = "tool evidence"; tool_evidence.status = common_plan_status::active;
    common_plan_step tool_step; tool_step.id = "read"; tool_step.title = "Read"; tool_step.objective = "Read source";
    tool_step.status = common_plan_step_status::active; tool_step.tool_call = common_plan_tool_call{"resource.read", R"({"uri":"resource://one"})"};
    tool_evidence.steps = {tool_step}; tool_evidence.active_step_id = "read"; assert(store.create(tool_evidence, error));
    auto missing_tool_observation = op(common_plan_operation_kind::complete_step, tool_evidence, "read");
    assert(!store.apply(missing_tool_observation, tool_evidence, error));
    auto prose_evidence = op(common_plan_operation_kind::complete_step, tool_evidence, "read"); prose_evidence.evidence_ids = {"model:claim"};
    assert(!store.apply(prose_evidence, tool_evidence, error));
    auto tool_observation = op(common_plan_operation_kind::record_observation, tool_evidence);
    tool_observation.observation = common_plan_observation{"tool:read:resource_read", "resource.read", "read result", 1.0f, {}, {}, 0};
    assert(store.apply(tool_observation, tool_evidence, error));
    auto observed_complete = op(common_plan_operation_kind::complete_step, tool_evidence, "read"); observed_complete.evidence_ids = {"tool:read:resource_read"};
    assert(store.apply(observed_complete, tool_evidence, error));

    common_plan_state bindable; bindable.id = "bindable"; bindable.goal = "test"; bindable.status = common_plan_status::active;
    common_plan_step target; target.id = "orient"; target.title = "Orient"; target.objective = "Inspect"; target.mode = common_plan_step_mode::reasoning; target.status = common_plan_step_status::active;
    bindable.steps = {target}; bindable.active_step_id = "orient"; assert(store.create(bindable, error));
    auto bind = op(common_plan_operation_kind::revise_step, bindable); auto replacement = target; replacement.mode = common_plan_step_mode::tool; replacement.selected_tool = "repository.search"; replacement.tool_call = common_plan_tool_call{"repository.search", R"({"query":"plan"})"}; bind.step = replacement; assert(store.apply(bind, bindable, error));
    assert(bindable.steps.front().tool_call && bindable.steps.front().selected_tool == "repository.search");
    auto alter_dependency = op(common_plan_operation_kind::revise_step, bindable); replacement.depends_on = {"missing"}; alter_dependency.step = replacement; assert(!store.apply(alter_dependency, bindable, error));
    auto alter_objective = op(common_plan_operation_kind::revise_step, bindable); replacement = bindable.steps.front(); replacement.objective = "changed"; alter_objective.step = replacement; assert(!store.apply(alter_objective, bindable, error));

    common_plan_route_binding initial_route{"route:v1", "dataset-analysis", "bp-v1", "workflow://dataset/analysis", "wf-v1", "graph-v1", "env-v1", "route-policy-v1"};
    common_plan_state route_plan; route_plan.id = "route-plan"; route_plan.goal = "route"; route_plan.status = common_plan_status::active; route_plan.route_binding = initial_route; assert(store.create(route_plan, error));
    auto model_transition = op(common_plan_operation_kind::request_route_transition, route_plan); model_transition.route_binding = initial_route; assert(!store.apply(model_transition, route_plan, error));
    common_plan_route_binding migrated = initial_route; migrated.route_id = "route:v2"; migrated.execution_envelope_fingerprint = "env-v2";
    common_plan_workflow_definition migrated_workflow;
    migrated_workflow.workflow_ref = "workflow://dataset/analysis";
    migrated_workflow.workflow_revision = "wf-v1";
    migrated_workflow.family = "dataset";
    migrated_workflow.graph_revision = "graph-v1";
    assert(common_plan_request_route_transition(store, route_plan.id, migrated,
        migrated_workflow, {"dataset.inspect"}, {"data-understanding-v1"},
        "host evidence requires a new route", route_plan, error));
    assert(route_plan.route_binding && route_plan.route_binding->route_id == "route:v2" &&
        route_plan.workflow_definition && route_plan.workflow_definition->workflow_ref == "workflow://dataset/analysis" &&
        route_plan.required_capabilities == std::vector<std::string>{"dataset.inspect"} &&
        route_plan.procedure_refs == std::vector<std::string>{"data-understanding-v1"});

    // A called graph retains the exact caller route and authority envelope.
    // The model cannot forge a return, and the host cannot return before the
    // child reaches its terminal state.
    common_plan_workflow_call_frame call_frame;
    call_frame.call_id = "diagnose@done->debug";
    call_frame.return_state = "resumed";
    call_frame.caller_workflow = route_plan.selected_workflow;
    call_frame.caller_definition = route_plan.workflow_definition;
    call_frame.caller_route = route_plan.route_binding;
    call_frame.caller_required_capabilities = route_plan.required_capabilities;
    call_frame.caller_procedure_refs = route_plan.procedure_refs;
    call_frame.child_step_start_index = route_plan.steps.size();
    common_plan_route_binding child_route = migrated;
    child_route.route_id = "route:debug";
    child_route.workflow_ref = "workflow://development/debug";
    child_route.continuation_link_id = call_frame.call_id;
    common_plan_workflow_definition child_definition;
    child_definition.workflow_ref = child_route.workflow_ref;
    child_definition.workflow_revision = child_route.workflow_revision;
    child_definition.graph_revision = child_route.graph_revision;
    child_definition.terminal_states = {"done"};
    common_plan_step child_step;
    child_step.id = "debug-start";
    child_step.title = "Start debugger";
    child_step.objective = "Inspect failure";
    child_step.mode = common_plan_step_mode::tool;
    child_step.tool_call = common_plan_tool_call{"debug.start", "{}"};
    common_plan_workflow_continuation_record call_record;
    call_record.link_id = call_frame.call_id;
    auto model_call = op(common_plan_operation_kind::request_route_transition, route_plan);
    model_call.route_binding = child_route;
    model_call.workflow_definition = child_definition;
    model_call.workflow_continuation_record = call_record;
    model_call.workflow_call_frame = call_frame;
    model_call.route_steps = {child_step};
    assert(!store.apply(model_call, route_plan, error));
    assert(common_plan_request_route_transition(store, route_plan.id, child_route,
        child_definition, {"debug.start"}, {}, "host called debugger", route_plan, error,
        call_record, {child_step}, std::nullopt, route_plan.version, call_frame));
    assert(route_plan.workflow_call_stack.size() == 1 && route_plan.route_binding->route_id == "route:debug");
    auto child_activate = op(common_plan_operation_kind::activate_step, route_plan, child_step.id);
    assert(store.apply(child_activate, route_plan, error));
    auto return_child = op(common_plan_operation_kind::return_from_workflow, route_plan);
    return_child.host_authorized = true;
    return_child.value = call_frame.call_id;
    assert(!store.apply(return_child, route_plan, error));
    auto child_result = op(common_plan_operation_kind::record_observation, route_plan);
    child_result.observation = common_plan_observation{"tool:debug-start:done", "debug.start", R"({"ok":true})", 1.0f};
    assert(store.apply(child_result, route_plan, error));
    auto child_complete = op(common_plan_operation_kind::complete_step, route_plan, child_step.id);
    child_complete.evidence_ids = {child_result.observation->id};
    assert(store.apply(child_complete, route_plan, error));
    return_child = op(common_plan_operation_kind::return_from_workflow, route_plan);
    return_child.value = call_frame.call_id;
    assert(!store.apply(return_child, route_plan, error));
    return_child.host_authorized = true;
    assert(store.apply(return_child, route_plan, error));
    assert(route_plan.workflow_call_stack.empty() && route_plan.route_binding->route_id == "route:v2" &&
        route_plan.required_capabilities == std::vector<std::string>{"dataset.inspect"});

    assert(!common_plan_workflow_owns_step(route_plan, call_frame.child_step_start_index));
    assert(common_plan_workflow_completed_state(route_plan, *route_plan.workflow_definition) == "resumed");
    auto forged_return = op(common_plan_operation_kind::record_observation, route_plan);
    forged_return.observation = common_plan_observation{"forged-return", "workflow_return", "{}", 1.0f};
    assert(!store.apply(forged_return, route_plan, error));

    common_plan_state repairable; repairable.id = "repairable"; repairable.goal = "repair"; repairable.status = common_plan_status::active;
    common_plan_step failed; failed.id = "fetch"; failed.title = "Fetch"; failed.objective = "Fetch evidence"; failed.status = common_plan_step_status::failed; failed.selected_tool = "lookup"; failed.tool_call = common_plan_tool_call{"lookup", R"({"id":"old"})"};
    repairable.steps = {failed}; assert(store.create(repairable, error));
    auto reset = op(common_plan_operation_kind::reset_step, repairable, "fetch"); assert(store.apply(reset, repairable, error)); assert(repairable.steps.front().status == common_plan_step_status::pending);
    auto activate_repair = op(common_plan_operation_kind::activate_step, repairable, "fetch"); assert(store.apply(activate_repair, repairable, error));
    auto fail_again = op(common_plan_operation_kind::fail_step, repairable, "fetch"); assert(store.apply(fail_again, repairable, error));
    auto replace = op(common_plan_operation_kind::replace_step, repairable, "fetch"); auto corrected = repairable.steps.front(); corrected.tool_call = common_plan_tool_call{"lookup", R"({"id":"new"})"}; replace.step = corrected; assert(store.apply(replace, repairable, error));
    assert(repairable.steps.front().status == common_plan_step_status::pending && repairable.steps.front().tool_call->arguments_json.find("new") != std::string::npos);

    common_plan_state completed; completed.id = "completed-step"; completed.goal = "completed"; completed.status = common_plan_status::active;
    common_plan_step done_step; done_step.id = "done"; done_step.title = "Done"; done_step.status = common_plan_step_status::completed;
    completed.steps = {done_step}; assert(store.create(completed, error));
    auto reset_completed = op(common_plan_operation_kind::reset_step, completed, "done"); assert(!store.apply(reset_completed, completed, error));
    auto replace_completed = op(common_plan_operation_kind::replace_step, completed, "done"); replace_completed.step = done_step; assert(!store.apply(replace_completed, completed, error));
    // A replacement can introduce a cycle through an existing descendant,
    // even when the replacement does not directly depend on itself.
    common_plan_state cycle_plan; cycle_plan.id="replacement-cycle";cycle_plan.status=common_plan_status::active;
    common_plan_step cycle_a{"a","A","First"},cycle_b{"b","B","Second"};
    cycle_b.depends_on={"a"};cycle_plan.steps={cycle_a,cycle_b};
    assert(store.create(cycle_plan,error));
    auto cyclic_replace=op(common_plan_operation_kind::replace_step,cycle_plan,"a");
    cycle_a.depends_on={"b"};cyclic_replace.step=cycle_a;
    assert(!store.apply(cyclic_replace,cycle_plan,error) && error.find("cycle")!=std::string::npos);
    store.close(); return 0;
}
