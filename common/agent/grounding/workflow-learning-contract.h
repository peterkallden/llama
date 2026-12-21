#pragma once
#include "workflow-grounding.h"

// A projection of an existing step-bound requirement, not a new task oracle.
// This checks decision alignment only; source freshness and result completeness
// remain evidence from the original host execution.
inline bool common_agent_verify_learning_result_decision(
        const nlohmann::ordered_json & spec, const common_agent_tool_call & call,
        common_agent_grounding_result & checked) {
    using json = nlohmann::ordered_json;
    try {
        if (!spec.is_object() || spec.value("schema", "") != "alc-workflow-result-contract.v1" ||
                !spec.contains("requirement") || !spec.contains("executed_call")) return false;
        const auto & envelope = spec.at("requirement");
        const auto tool = spec.at("tool").get<std::string>();
        const auto profile = envelope.at("profile").get<std::string>();
        if (!common_agent_result_contract_available(tool, profile) ||
                envelope.value("schema", "") != "analysis-result.v1" ||
                envelope.at("workflow").get<std::string>().empty() ||
                envelope.at("workflow_revision").get<std::string>().empty()) return false;
        std::string normalized, error;
        if (!common_agent_validate_result_requirement(profile, envelope.at("value").dump(), normalized, error)) return false;
        common_plan_state plan;
        plan.workflow_definition.emplace();
        plan.workflow_definition->workflow_ref = envelope.at("workflow");
        plan.workflow_definition->workflow_revision = envelope.at("workflow_revision");
        plan.workflow_definition->result_contracts = {{tool, profile}};
        common_plan_step step;
        step.id = spec.at("step_id");
        step.status = common_plan_step_status::active;
        step.tool_call = common_plan_tool_call{tool, call.arguments_json};
        step.tool_call->result_requirement_json = envelope.dump();
        plan.steps = {step};
        common_agent_request request;
        const auto version = envelope.value("source_version", json::object());
        if (!version.is_object()) return false;
        common_agent_dataset_descriptor dataset;
        dataset.ref.uri = envelope.at("value").at("dataset");
        dataset.ref.content_hash = version.value("content_hash", "");
        dataset.read_context_id = version.value("read_context_id", "");
        request.available_datasets = {dataset};
        checked = common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
            step.id, call.arguments_json, "{}", tool);
        if (call.name != tool) { checked.passed = false; checked.summary = "tool differs from bound result contract"; }
        const auto & executed = spec.at("executed_call");
        if (!executed.is_object() || executed.at("name") != tool || !executed.at("arguments").is_object()) return false;
        // Result evidence applies to the actual original invocation, including
        // scan limits and other options not specified by the task requirement.
        auto actual_arguments = nlohmann::json::parse(call.arguments_json, nullptr, false);
        auto executed_arguments = nlohmann::json::parse(executed.at("arguments").dump());
        if (!actual_arguments.is_object()) return false;
        for (const auto * field : {"dataset", "columns", "group_by"}) {
            if (executed_arguments.value(field,nlohmann::json::array()) !=
                    nlohmann::json::parse(envelope.at("value").at(field).dump())) return false;
            // These fields were independently checked above. In particular,
            // omitted and explicit empty grouping have the same meaning.
            actual_arguments.erase(field); executed_arguments.erase(field);
        }
        if (call.name != executed.at("name") || actual_arguments != executed_arguments) {
            checked.passed = false; checked.summary = "decision has no matched original execution-result evidence";
        }
        return !checked.records.empty();
    } catch (...) { return false; }
}
