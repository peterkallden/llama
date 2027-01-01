#pragma once

#include "plan/plan-workflow-binding.h"

// Persistence codec for the host-owned workflow return point. Both durable
// stores use it so restart behavior cannot depend on the selected backend.
inline nlohmann::ordered_json common_plan_route_binding_to_json(
        const common_plan_route_binding & binding) {
    return {{"route_id", binding.route_id}, {"blueprint_ref", binding.blueprint_ref},
        {"blueprint_revision", binding.blueprint_revision}, {"workflow_ref", binding.workflow_ref},
        {"workflow_revision", binding.workflow_revision}, {"graph_revision", binding.graph_revision},
        {"execution_envelope_fingerprint", binding.execution_envelope_fingerprint},
        {"policy_revision", binding.policy_revision}, {"continuation_link_id", binding.continuation_link_id},
        {"continuation_source_fingerprint", binding.continuation_source_fingerprint},
        {"workflow_step_start_index", binding.workflow_step_start_index}};
}

inline common_plan_route_binding common_plan_route_binding_from_json(
        const nlohmann::ordered_json & value) {
    return {value.value("route_id", std::string{}), value.value("blueprint_ref", std::string{}),
        value.value("blueprint_revision", std::string{}), value.value("workflow_ref", std::string{}),
        value.value("workflow_revision", std::string{}), value.value("graph_revision", std::string{}),
        value.value("execution_envelope_fingerprint", std::string{}), value.value("policy_revision", std::string{}),
        value.value("continuation_link_id", std::string{}), value.value("continuation_source_fingerprint", std::string{}),
        value.value("workflow_step_start_index", size_t(0))};
}

template <typename SerializeDefinition>
nlohmann::ordered_json common_plan_workflow_call_to_json(
        const common_plan_workflow_call_frame & frame, SerializeDefinition serialize_definition) {
    nlohmann::ordered_json value = {{"call_id", frame.call_id}, {"return_state", frame.return_state},
        {"caller_method_phase_id", frame.caller_method_phase_id},
        {"caller_required_capabilities", frame.caller_required_capabilities},
        {"caller_procedure_refs", frame.caller_procedure_refs},
        {"child_step_start_index", frame.child_step_start_index}};
    if (frame.caller_workflow) value["caller_workflow"] = common_plan_workflow_binding_to_json(*frame.caller_workflow);
    if (frame.caller_definition) value["caller_definition"] = serialize_definition(*frame.caller_definition);
    if (frame.caller_route) value["caller_route"] = common_plan_route_binding_to_json(*frame.caller_route);
    return value;
}

template <typename ParseDefinition>
common_plan_workflow_call_frame common_plan_workflow_call_from_json(
        const nlohmann::ordered_json & value, ParseDefinition parse_definition) {
    common_plan_workflow_call_frame frame;
    frame.call_id = value.value("call_id", std::string{});
    frame.return_state = value.value("return_state", std::string{});
    frame.caller_method_phase_id = value.value("caller_method_phase_id", std::string{});
    frame.caller_required_capabilities = value.value("caller_required_capabilities", std::vector<std::string>{});
    frame.caller_procedure_refs = value.value("caller_procedure_refs", std::vector<std::string>{});
    frame.child_step_start_index = value.value("child_step_start_index", size_t(0));
    if (value.contains("caller_workflow") && value["caller_workflow"].is_object())
        frame.caller_workflow = common_plan_workflow_binding_from_json(value["caller_workflow"]);
    if (value.contains("caller_definition") && value["caller_definition"].is_object())
        frame.caller_definition = parse_definition(value["caller_definition"]);
    if (value.contains("caller_route") && value["caller_route"].is_object())
        frame.caller_route = common_plan_route_binding_from_json(value["caller_route"]);
    return frame;
}
