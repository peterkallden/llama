#pragma once
#include "workflow-grounding.h"
#include <algorithm>

// Replay only an exact model-to-execution binding observed at the authorized
// host seam. No alias is guessed and no generated text is rewritten.
inline bool common_agent_apply_learning_decision_binding(
        const nlohmann::ordered_json & spec, const common_agent_tool_call & model_call,
        common_agent_tool_call & execution_call) {
    execution_call = model_call;
    if (!spec.contains("decision_binding")) return true;
    try {
        const auto & binding = spec.at("decision_binding");
        if (binding.value("schema", "") != "host-tool-decision-binding.v1" || binding.dump().size() > 65536) return false;
        const auto & model = binding.at("model_call");
        const auto & executed = binding.at("execution_call");
        if (!model.at("name").is_string() || model.at("name").get<std::string>().empty() ||
                model.at("name") != executed.at("name") || !model.at("arguments").is_object() ||
                !executed.at("arguments").is_object()) return false;
        const auto same_json = [](const auto & left, const auto & right) {
            return nlohmann::json::parse(left.dump()) == nlohmann::json::parse(right.dump());
        };
        if (spec.contains("executed_call") && !same_json(spec.at("executed_call"), executed)) return false;
        const auto arguments = nlohmann::json::parse(model_call.arguments_json, nullptr, false);
        if (!arguments.is_object()) return false;
        if (model_call.name == model.at("name") && arguments == nlohmann::json::parse(model.at("arguments").dump())) {
            execution_call.name = executed.at("name");
            execution_call.arguments_json = executed.at("arguments").dump();
        }
        return true;
    } catch (...) { return false; }
}

// A projection of an existing step-bound requirement, not a new task oracle.
// This checks decision alignment only; source freshness and result completeness
// remain evidence from the original host execution.
inline bool common_agent_verify_learning_result_decision(
        const nlohmann::ordered_json & spec, const common_agent_tool_call & model_call,
        common_agent_grounding_result & checked) {
    using json = nlohmann::ordered_json;
    try {
        common_agent_tool_call call;
        if (!common_agent_apply_learning_decision_binding(spec, model_call, call)) return false;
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

inline bool common_agent_verify_learning_workflow_checks(
        const nlohmann::ordered_json & spec, const common_agent_tool_call & model_call,
        common_agent_grounding_result & checked) {
    using json=nlohmann::ordered_json;
    try {
        common_agent_tool_call call;
        if (!common_agent_apply_learning_decision_binding(spec, model_call, call)) return false;
        if(spec.value("schema","")!="alc-workflow-check-contract.v1" || !spec.at("checks").is_array() ||
                spec.at("checks").empty() || spec.at("checks").size()>32 || spec.dump().size()>256*1024 ||
                spec.at("workflow_ref").get<std::string>().empty() || spec.at("workflow_revision").get<std::string>().empty())return false;
        checked={};
        if(spec.contains("base_contract")) {
            if(!common_agent_verify_learning_result_decision(spec.at("base_contract"),call,checked))return false;
        } else if(call.name!=spec.at("executed_call").at("name") ||
                nlohmann::json::parse(call.arguments_json)!=nlohmann::json::parse(spec.at("executed_call").at("arguments").dump())) {
            checked.passed=false;checked.summary="no matched original execution-result evidence";
        }
        const auto arguments=json::parse(call.arguments_json);
        bool meaningful=spec.contains("base_contract");
        for(const auto & replay:spec.at("checks")) {
            for(const auto * side:{"left","right"})if(replay.at(side).is_object()) {
                const auto source=replay.at(side).value("source","");
                if(source=="arguments" || source=="result")meaningful=true;
            }
            if(replay.at("record").at("workflow_revision")!=spec.at("workflow_revision"))return false;
            const auto phase=replay.at("record").at("phase").get<std::string>();
            if(phase!="before_tool" && phase!="after_tool")return false;
            const auto status=common_agent_replay_workflow_learning_check(replay,arguments,
                phase=="before_tool"?json::object():spec.at("result"));
            checked.records.push_back({{"check",replay.at("record").at("check")},{"status",status}});
            if(status!="passed"){checked.passed=false;checked.summary+="workflow condition "+status+"; ";}
        }
        return meaningful;
    } catch(...) {return false;}
}

// Only declared claims and preserved fact coverage are verified. Free prose is
// deliberately outside this contract; no natural-language truth oracle exists.
inline bool common_agent_verify_learning_grounded_answer(
        const nlohmann::ordered_json & spec,const std::string & text,
        common_agent_grounding_result & checked,bool & parsed) {
    using json=nlohmann::ordered_json;
    parsed=false;
    try {
        if(spec.value("schema","")!="alc-grounded-claims-contract.v1" ||
                !spec.at("handles").is_array() || spec.at("handles").empty() || spec.at("handles").size()>16 ||
                !spec.at("required_handles").is_array() || spec.at("required_handles").empty() ||
                spec.dump().size()>256*1024 || spec.at("workflow_ref").get<std::string>().empty() ||
                spec.at("workflow_revision").get<std::string>().empty())return false;
        std::string answer,error;json claims;
        parsed=common_agent_parse_grounded_draft(text,false,answer,claims,error);
        if(!parsed){checked.passed=false;checked.summary=error;return true;}
        std::vector<common_agent_research_verification_claim> verified;
        checked=common_agent_verify_declared_claims(claims,spec.at("handles"),verified);
        for(const auto & required:spec.at("required_handles")) {
            if(std::none_of(claims.begin(),claims.end(),[&](const auto & c){return c.at("handle")==required;})) {
                checked.passed=false;checked.summary+="missing preserved fact; ";
            }
        }
        const json payload{{"answer",answer},{"claims",claims},{"verified_claims",checked.records}};
        if(spec.contains("checks"))for(const auto & replay:spec.at("checks")) {
            if(replay.at("record").at("phase")!="before_answer" || replay.at("record").at("workflow_revision")!=spec.at("workflow_revision"))return false;
            const auto status=common_agent_replay_workflow_learning_check(replay,json::object(),payload);
            checked.records.push_back({{"check",replay.at("record").at("check")},{"status",status}});
            if(status!="passed") {
                checked.passed=false;checked.summary+="answer workflow condition "+status+"; ";
            }
        }
        return true;
    } catch(...){return false;}
}
