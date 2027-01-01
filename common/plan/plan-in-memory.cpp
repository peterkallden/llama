#include "plan/plan-in-memory.h"
#include <algorithm>
#include <utility>
#include <nlohmann/json.hpp>

namespace {

bool initial_plan_has_verified_tool_completions(
        const common_plan_state & plan, std::string & error) {
    for (const auto & step : plan.steps) {
        if (step.status != common_plan_step_status::completed || !step.tool_call) continue;
        const std::string prefix = "tool:" + step.id + ":";
        const bool observed = std::any_of(plan.observations.begin(), plan.observations.end(),
            [&](const common_plan_observation & observation) {
                return observation.source == step.tool_call->name &&
                    observation.id.rfind(prefix, 0) == 0;
            });
        if (!observed) {
            error = "initial completed tool step requires its verified tool observation";
            return false;
        }
    }
    error.clear();
    return true;
}

} // namespace

common_plan_in_memory_store::common_plan_in_memory_store(common_plan_policy policy) : policy(std::move(policy)) {}
bool common_plan_in_memory_store::open(const std::string &, std::string & error) { opened = true; error.clear(); return true; }
void common_plan_in_memory_store::close() { opened = false; plans.clear(); events.clear(); }
bool common_plan_in_memory_store::create(const common_plan_state & plan, std::string & error) {
    if (!opened) { error = "plan store is not open"; return false; }
    if (plan.id.empty() || plans.count(plan.id)) { error = "plan id is empty or already exists"; return false; }
    // `create` is a persistence boundary too.  A materializer must not be
    // able to seed an already-completed tool node and thereby bypass the
    // operation policy that ordinarily requires host-produced evidence.
    if (!initial_plan_has_verified_tool_completions(plan, error)) return false;
    plans.emplace(plan.id, plan);
    error.clear();
    return true;
}
bool common_plan_in_memory_store::restore_history(const std::string & plan_id, std::vector<common_plan_event> history, std::string & error) { if (!opened || !plans.count(plan_id)) { error = "plan store is not open or plan is unavailable"; return false; } events[plan_id] = std::move(history); error.clear(); return true; }
std::optional<common_plan_state> common_plan_in_memory_store::get(const std::string & id, std::string & error) { if (!opened) { error = "plan store is not open"; return std::nullopt; } error.clear(); auto it = plans.find(id); return it == plans.end() ? std::nullopt : std::optional<common_plan_state>(it->second); }
std::vector<common_plan_state> common_plan_in_memory_store::list(std::string & error) { std::vector<common_plan_state> result; if (!opened) { error = "plan store is not open"; return result; } for (const auto & entry : plans) result.push_back(entry.second); error.clear(); return result; }
std::vector<common_plan_event> common_plan_in_memory_store::history(const std::string & id, std::string & error) { if (!opened) { error = "plan store is not open"; return {}; } error.clear(); return events[id]; }
bool common_plan_in_memory_store::erase(const std::string & id, std::string & error) { if (!opened) { error = "plan store is not open"; return false; } plans.erase(id); events.erase(id); error.clear(); return true; }
bool common_plan_in_memory_store::apply(const common_plan_operation & op, common_plan_state & updated, std::string & error) {
    if (!opened) { error = "plan store is not open"; return false; } auto it = plans.find(op.plan_id); if (it == plans.end()) { error = "plan not found"; return false; }
    common_plan_state next = it->second; auto result = policy.validate(next, op); if (!result.allowed) { events[op.plan_id].push_back({(uint64_t) events[op.plan_id].size() + 1, next.version, next.version, op, false, result.reason, 0}); error = result.reason; return false; }
    auto find = [&](const std::string & id) -> common_plan_step * { for (auto & step : next.steps) if (step.id == id) return &step; return nullptr; };
    switch (op.kind) {
        case common_plan_operation_kind::revise_goal: next.goal = op.value.value_or(""); break;
        case common_plan_operation_kind::add_step: next.steps.push_back(*op.step); break;
        case common_plan_operation_kind::revise_step: *find(op.step->id) = *op.step; break;
        case common_plan_operation_kind::replace_step: {
            auto replacement = *op.step;
            replacement.status = common_plan_step_status::pending;
            replacement.result_summary.reset();
            replacement.blocked_by.clear();
            *find(*op.step_id) = std::move(replacement);
            if (next.active_step_id == op.step_id) next.active_step_id.reset();
            next.status = common_plan_status::active;
            break;
        }
        case common_plan_operation_kind::remove_step: next.steps.erase(std::remove_if(next.steps.begin(), next.steps.end(), [&](const auto & s) { return s.id == *op.step_id; }), next.steps.end()); break;
        case common_plan_operation_kind::add_dependency: find(*op.step_id)->depends_on.push_back(*op.target_id); break;
        case common_plan_operation_kind::remove_dependency: { auto & v = find(*op.step_id)->depends_on; v.erase(std::remove(v.begin(), v.end(), *op.target_id), v.end()); break; }
        case common_plan_operation_kind::add_constraint: next.constraints.push_back(*op.constraint); break;
        case common_plan_operation_kind::add_assumption: next.assumptions.push_back(*op.assumption); break;
        case common_plan_operation_kind::invalidate_assumption: for (auto & a : next.assumptions) if (a.id == *op.target_id) a.valid = false; break;
        case common_plan_operation_kind::record_observation: next.observations.push_back(*op.observation); break;
        case common_plan_operation_kind::set_next_action: next.next_action = op.value; break;
        case common_plan_operation_kind::activate_step: case common_plan_operation_kind::unblock_step: find(*op.step_id)->status = common_plan_step_status::active; next.active_step_id = op.step_id; next.status = common_plan_status::active; break;
        case common_plan_operation_kind::reset_step: find(*op.step_id)->status = common_plan_step_status::pending; find(*op.step_id)->result_summary.reset(); find(*op.step_id)->blocked_by.clear(); if (next.active_step_id == op.step_id) next.active_step_id.reset(); next.status = common_plan_status::active; break;
        case common_plan_operation_kind::complete_step: find(*op.step_id)->status = common_plan_step_status::completed; if (next.active_step_id == op.step_id) next.active_step_id.reset(); break;
        case common_plan_operation_kind::block_step: find(*op.step_id)->status = common_plan_step_status::blocked; if (next.active_step_id == op.step_id) next.active_step_id.reset(); break;
        case common_plan_operation_kind::fail_step: find(*op.step_id)->status = common_plan_step_status::failed; if (next.active_step_id == op.step_id) next.active_step_id.reset(); break;
        case common_plan_operation_kind::skip_step: find(*op.step_id)->status = common_plan_step_status::skipped; break;
        case common_plan_operation_kind::complete_plan: next.status = common_plan_status::completed; break;
        case common_plan_operation_kind::request_route_transition:
            if (op.workflow_call_frame) next.workflow_call_stack.push_back(*op.workflow_call_frame);
            next.route_binding = op.route_binding;
            if (next.route_binding) next.route_binding->workflow_step_start_index = next.steps.size();
            if (op.workflow_continuation_record) {
                next.workflow_continuation_history.push_back(*op.workflow_continuation_record);
            }
            if (op.workflow_definition) {
                next.workflow_definition = op.workflow_definition;
                next.selected_workflow = common_plan_workflow_binding{
                    op.workflow_definition->workflow_ref,
                    op.workflow_definition->workflow_revision};
                if (std::none_of(next.workflow_bindings.begin(), next.workflow_bindings.end(),
                        [&](const auto & binding) {
                            return binding.workflow_ref == next.selected_workflow->workflow_ref &&
                                binding.workflow_revision == next.selected_workflow->workflow_revision;
                        })) {
                    next.workflow_bindings.push_back(*next.selected_workflow);
                }
            }
            next.required_capabilities = op.route_required_capabilities;
            next.procedure_refs = op.route_procedure_refs;
            if (!op.route_steps.empty()) {
                for (auto & step : next.steps) {
                    if (common_plan_step_effective_mode(step) != common_plan_step_mode::final_response ||
                            step.status == common_plan_step_status::completed || step.status == common_plan_step_status::skipped) continue;
                    if (step.status == common_plan_step_status::active) {
                        step.status = common_plan_step_status::pending;
                        if (next.active_step_id == step.id) next.active_step_id.reset();
                    }
                    step.depends_on.push_back(op.route_steps.back().id);
                }
                next.steps.insert(next.steps.end(), op.route_steps.begin(), op.route_steps.end());
            }
            if (op.route_handoff) next.observations.push_back(*op.route_handoff);
            next.status = common_plan_status::active;
            break;
        case common_plan_operation_kind::return_from_workflow: {
            const auto frame = next.workflow_call_stack.back();
            next.workflow_call_stack.pop_back();
            nlohmann::ordered_json outcome={{"start",frame.child_step_start_index},{"end",next.steps.size()},
                {"return_state",frame.return_state},{"method_phase_id",frame.caller_method_phase_id},
                {"caller_start",frame.caller_route ? frame.caller_route->workflow_step_start_index : 0}};
            std::vector<std::string> evidence;
            if (!next.observations.empty() && next.observations.back().source=="response_review") {
                const auto review=nlohmann::ordered_json::parse(next.observations.back().summary,nullptr,false);
                if (review.is_object() && review.contains("child_result")) {
                    outcome["result"]=review["child_result"];
                    evidence.push_back(next.observations.back().id);
                }
            }
            next.observations.push_back({"workflow-return:" + std::to_string(next.version), "workflow_return",
                outcome.dump(),1.0f,evidence});
            next.selected_workflow = frame.caller_workflow;
            next.workflow_definition = frame.caller_definition;
            next.route_binding = frame.caller_route;
            next.required_capabilities = frame.caller_required_capabilities;
            next.procedure_refs = frame.caller_procedure_refs;
            next.status = common_plan_status::active;
            break;
        }
        case common_plan_operation_kind::fail_plan: next.status = common_plan_status::failed; break;
        default: break;
    }
    ++next.version; it->second = next; updated = next; events[op.plan_id].push_back({(uint64_t) events[op.plan_id].size() + 1, op.expected_version, next.version, op, true, op.reason_summary, 0}); error.clear(); return true;
}
