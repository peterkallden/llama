#include "agent/thinking/reflection-json.h"
#include "json-schema-validator.h"
#include "agent/tooling/schema/tool-output-codec.h"
#include "plan/plan-json.h"

#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <sstream>
#include <set>

namespace {

// Workflow-generated IDs can include a blueprint identity and transition.
// The plan policy subsequently resolves IDs against the host-owned plan.
constexpr size_t max_reflection_step_id_length = 4096;

bool parse_string_array(const common_json_contract_value & value, size_t max_items, size_t max_length, std::vector<std::string> & out, std::string & error) {
    if (!value.is_array() || value.size() > max_items) { error = "reflection string list is invalid"; return false; }
    out.clear();
    for (const auto & item : value) {
        if (!item.is_string()) { error = "reflection string list must contain only strings"; return false; }
        const auto parsed = item.get<std::string>();
        if (parsed.empty() || parsed.size() > max_length) { error = "reflection string list item is invalid"; return false; }
        out.push_back(parsed);
    }
    return true;
}

bool is_authorized_step_id(const std::string & id, const std::vector<std::string> & authorized_step_ids) {
    return std::find(authorized_step_ids.begin(), authorized_step_ids.end(), id) != authorized_step_ids.end();
}

bool parse_step_id_array(const common_json_contract_value & value, size_t max_items,
        const std::vector<std::string> & authorized_step_ids,
        std::vector<std::string> & out, std::string & error) {
    if (!value.is_array() || value.size() > max_items) { error = "reflection step ID list is invalid"; return false; }
    out.clear();
    for (const auto & item : value) {
        if (!item.is_string()) { error = "reflection step ID list must contain only strings"; return false; }
        const auto parsed = item.get<std::string>();
        if (parsed.empty() || parsed.size() > max_reflection_step_id_length ||
                (parsed.size() > 64 && !is_authorized_step_id(parsed, authorized_step_ids))) {
            error = "reflection step ID is invalid"; return false;
        }
        out.push_back(parsed);
    }
    return true;
}

bool parse_optional_step_ids(const common_json_contract_value & object, const char * key, size_t max_items,
        const std::vector<std::string> & authorized_step_ids,
        std::vector<std::string> & out, std::string & error) {
    if (!object.contains(key)) { out.clear(); return true; }
    return parse_step_id_array(object[key], max_items, authorized_step_ids, out, error);
}

bool parse_dependencies(const common_json_contract_value & source, const std::vector<std::string> & authorized_step_ids,
        std::vector<std::string> & dependencies, std::string & error) {
    const auto it = source.contains("after") ? source.find("after") : source.find("depends_on");
    if (it == source.end()) { dependencies.clear(); return true; }
    if (it->is_string()) {
        const auto dependency = it->get<std::string>();
        if (dependency.empty() || dependency.size() > max_reflection_step_id_length ||
                (dependency.size() > 64 && !is_authorized_step_id(dependency, authorized_step_ids))) {
            error = "reflection dependency is invalid"; return false;
        }
        dependencies = {dependency}; return true;
    }
    return parse_step_id_array(*it, 8, authorized_step_ids, dependencies, error);
}

std::string next_generated_repair_id(size_t index, const std::set<std::string> & seen_ids) {
    std::string id = "repair_" + std::to_string(index);
    while (seen_ids.count(id)) {
        ++index;
        id = "repair_" + std::to_string(index);
    }
    return id;
}

bool normalize_tool_arguments_contract(
    const std::string & tool_name,
    const common_json_contract_value & arguments,
    std::string & normalized_arguments,
    std::string & error) {
    common_plan_tool_arguments_contract contract;
    if (!common_plan_parse_tool_arguments_contract_value(
            tool_name,
            arguments,
            contract,
            error)) {
        return false;
    }
    return common_plan_serialize_tool_arguments_contract_json(
        tool_name,
        contract,
        normalized_arguments,
        error);
}

bool parse_compact_tool(
    const common_json_contract_value & item,
    common_plan_step & step,
    std::string & error) {
    if (!item.contains("tool")) return true;
    const auto & tool = item["tool"];
    std::string name;
    common_json_contract_value arguments = common_json_contract_value::object();
    if (tool.is_string()) name = tool.get<std::string>();
    else if (tool.is_object() && tool.contains("name") && tool["name"].is_string()) {
        name = tool["name"].get<std::string>();
        if (tool.contains("arguments")) arguments = tool["arguments"];
        else if (tool.contains("args")) arguments = tool["args"];
    } else {
        error = "invalid reflection add_steps tool payload";
        return false;
    }
    if (item.contains("args")) arguments = item["args"];
    const bool memory_id_tool = name == "memory.get" ||
        name == "memory.propose_update" || name == "memory.propose_forget";
    if (!arguments.is_object() && !(memory_id_tool && arguments.is_string())) {
        error = "reflection add_steps tool arguments must be an object";
        return false;
    }
    std::string normalized_arguments;
    if (!normalize_tool_arguments_contract(name, arguments, normalized_arguments, error)) return false;
    step.tool_call = common_plan_tool_call{name, normalized_arguments};
    step.selected_tool = name;
    return true;
}

bool parse_compact_replace_step(
    const common_json_contract_value & item,
    common_plan_operation & op,
    std::string & error,
    const std::string & inferred_step_id,
    const std::vector<std::string> & authorized_step_ids) {
    if (!item.is_object()) { error = "invalid reflection replace_steps item"; return false; }
    std::string step_id;
    if (item.contains("step_id") && item["step_id"].is_string() && !item["step_id"].get<std::string>().empty()) step_id = item["step_id"].get<std::string>();
    else if (item.contains("id") && item["id"].is_string() && !item["id"].get<std::string>().empty()) step_id = item["id"].get<std::string>();
    else if (!item.contains("step_id") && !item.contains("id") && !inferred_step_id.empty()) step_id = inferred_step_id;
    else { error = "reflection replace_steps requires a non-empty step_id (or a host-bound repair target)"; return false; }
    if (!inferred_step_id.empty() && step_id != inferred_step_id) {
        error = "reflection replacement target conflicts with the host-bound plan step";
        return false;
    }
    common_plan_step parsed;
    parsed.id = step_id;
    if (item.contains("title") && !item["title"].is_string()) { error = "reflection replace_steps title must be a string"; return false; }
    if (item.contains("objective") && !item["objective"].is_string()) { error = "reflection replace_steps objective must be a string"; return false; }
    if (item.contains("contribution") && !item["contribution"].is_string()) { error = "reflection replace_steps contribution must be a string"; return false; }
    parsed.title = item.value("title", step_id);
    parsed.objective = item.value("objective", std::string("Repair the failed step after reflection."));
    parsed.intended_contribution = item.value("contribution", parsed.objective);
    if (!parse_dependencies(item, authorized_step_ids, parsed.depends_on, error)) return false;
    if (item.contains("required_evidence") && !parse_string_array(item["required_evidence"], 8, 128, parsed.required_evidence, error)) return false;
    if (item.contains("source_memory_ids") && !parse_string_array(item["source_memory_ids"], 8, 128, parsed.source_memory_ids, error)) return false;
    if (!parse_compact_tool(item, parsed, error)) return false;
    if (item.contains("mode")) {
        if (!item["mode"].is_string()) { error = "reflection replace_steps mode must be a string"; return false; }
        const auto mode = item["mode"].get<std::string>();
        if (mode == "tool") parsed.mode = common_plan_step_mode::tool;
        else if (mode == "reasoning") parsed.mode = common_plan_step_mode::reasoning;
        else if (mode == "final" || mode == "final_response") parsed.mode = common_plan_step_mode::final_response;
        else { error = "invalid reflection replace_steps mode"; return false; }
    } else if (parsed.tool_call) {
        parsed.mode = common_plan_step_mode::tool;
    }
    op.kind = common_plan_operation_kind::replace_step;
    op.step_id = step_id;
    op.reason_summary = item.value("reason_summary", std::string{});
    op.step = parsed;
    return true;
}

std::string trim_reflection_text(const std::string & text) {
    size_t first = 0;
    while (first < text.size() && std::isspace(static_cast<unsigned char>(text[first]))) ++first;
    size_t last = text.size();
    while (last > first && std::isspace(static_cast<unsigned char>(text[last - 1]))) --last;
    return text.substr(first, last - first);
}

bool parse_reflection_quoted_string(const std::string & text, std::string & value, std::string & error) {
    const auto parsed = nlohmann::json::parse(text, nullptr, false);
    if (!parsed.is_string()) {
        error = "reflection DSL value must be a quoted string";
        return false;
    }
    value = parsed.get<std::string>();
    return true;
}

bool parse_reflection_dsl_tool(const std::string & source, nlohmann::json & output, std::string & error) {
    common_agent_tool_call call;
    if (!common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl, source, call, error)) return false;
    const auto arguments = nlohmann::json::parse(call.arguments_json, nullptr, false);
    const bool memory_id_tool = call.name == "memory.get" ||
        call.name == "memory.propose_update" || call.name == "memory.propose_forget";
    if (!arguments.is_object() && !(memory_id_tool && arguments.is_string())) {
        error = "reflection DSL tool arguments must be an object";
        return false;
    }
    output = {{"tool", call.name}, {"args", arguments}};
    return true;
}

// Outline directives have named fields and quoted text. Whitespace between
// consecutive work_phase directives is a delimiter, never part of a field.
// Keep quoted content and structured values byte-for-byte unchanged.
std::string split_outline_directives(const std::string & text) {
    std::istringstream input(text);
    std::string line, output;
    while (std::getline(input,line)) {
        line=trim_reflection_text(line);
        const bool outline_line=line.rfind("work_plan ",0)==0 || line.rfind("work_phase ",0)==0;
        bool quoted=false, escaped=false;
        size_t depth=0;
        for (size_t i=0;i<line.size();++i) {
            const char ch=line[i];
            if (quoted) {
                if (escaped) escaped=false;
                else if (ch=='\\') escaped=true;
                else if (ch=='\"') quoted=false;
            } else if (ch=='\"') quoted=true;
            else if (ch=='[' || ch=='{') ++depth;
            else if ((ch==']' || ch=='}') && depth) --depth;
            else if (outline_line && depth==0 && i>0 &&
                    std::isspace(static_cast<unsigned char>(line[i-1])) &&
                    line.compare(i,10,"work_phase")==0 && i+10<line.size() &&
                    std::isspace(static_cast<unsigned char>(line[i+10]))) {
                const auto preceding=line.find_last_not_of(" \t\r",i-1);
                if (preceding!=std::string::npos && line[preceding]!='=') {
                    while (!output.empty() && (output.back()==' ' || output.back()=='\t')) output.pop_back();
                    output+='\n';
                }
            }
            output+=ch;
        }
        output+='\n';
    }
    return output;
}

bool parse_reflection_dsl_fields(const std::string & source, nlohmann::json & output, std::string & error) {
    common_agent_tool_call call;
    if (!common_parse_model_tool_call(
            common_agent_tool_output_format::compact_dsl,
            "open! reflection.fields " + source,
            call,
            error)) return false;
    output = nlohmann::json::parse(call.arguments_json, nullptr, false);
    if (!output.is_object()) {
        error = "reflection DSL fields must form an object";
        return false;
    }
    return true;
}

bool parse_compact_add_step(
    const common_json_contract_value & item,
    size_t & generated_index,
    std::set<std::string> & seen_ids,
    std::optional<common_plan_step> & previous_step,
    common_plan_operation & op,
    const std::vector<std::string> & authorized_step_ids,
    std::string & error) {
    if (!item.is_object()) { error = "invalid reflection add_steps item"; return false; }
    common_plan_step parsed;
    if (item.contains("id")) {
        if (!item["id"].is_string() || item["id"].get<std::string>().empty()) { error = "reflection add_steps id must be a non-empty string"; return false; }
        parsed.id = item["id"].get<std::string>();
    } else {
        parsed.id = next_generated_repair_id(generated_index, seen_ids);
        ++generated_index;
    }
    if (!seen_ids.insert(parsed.id).second) { error = "duplicate reflection add_step id"; return false; }
    if (item.contains("title") && !item["title"].is_string()) { error = "reflection add_steps title must be a string"; return false; }
    if (item.contains("objective") && !item["objective"].is_string()) { error = "reflection add_steps objective must be a string"; return false; }
    if (item.contains("contribution") && !item["contribution"].is_string()) { error = "reflection add_steps contribution must be a string"; return false; }
    parsed.title = item.value("title", parsed.id);
    parsed.objective = item.value("objective", std::string("Repair the plan after reflection."));
    parsed.intended_contribution = item.value("contribution", parsed.objective);
    if (!parse_dependencies(item, authorized_step_ids, parsed.depends_on, error)) return false;
    if (parsed.depends_on.empty() && previous_step) parsed.depends_on = {previous_step->id};
    if (item.contains("required_evidence") && !parse_string_array(item["required_evidence"], 8, 128, parsed.required_evidence, error)) return false;
    if (item.contains("source_memory_ids") && !parse_string_array(item["source_memory_ids"], 8, 128, parsed.source_memory_ids, error)) return false;
    if (!parse_compact_tool(item, parsed, error)) return false;
    if (item.contains("mode")) {
        if (!item["mode"].is_string()) { error = "reflection add_steps mode must be a string"; return false; }
        const auto mode = item["mode"].get<std::string>();
        if (mode == "tool") parsed.mode = common_plan_step_mode::tool;
        else if (mode == "reasoning") parsed.mode = common_plan_step_mode::reasoning;
        else if (mode == "final" || mode == "final_response") parsed.mode = common_plan_step_mode::final_response;
        else { error = "invalid reflection add_steps mode"; return false; }
    } else if (parsed.tool_call) {
        parsed.mode = common_plan_step_mode::tool;
    }
    op.kind = common_plan_operation_kind::add_step;
    op.reason_summary = item.value("reason_summary", std::string{});
    op.step = parsed;
    previous_step = std::move(parsed);
    return true;
}

} // namespace

bool common_reflection_parse_json(
        const std::string & text,
        common_reflection_result & result,
        std::string & error,
        size_t max_operations,
        const std::string & inferred_replace_step_id,
        const std::vector<std::string> & authorized_step_ids) {
    common_json_contract_value j;
    if (!common_json_contract_parse_object(text, j, error)) return false;
    try {
        auto generation = std::move(result.generation);
        result = {};
        result.generation = std::move(generation);
        // Modern model replies select one action. Persisted legacy replies keep
        // their explicit decision and the existing consistency checks.
        if (!j.contains("decision") && j.contains("assurance_action") && j["assurance_action"].is_string()) {
            const auto action=j["assurance_action"].get<std::string>();
            j["decision"]=action=="accept"?"accept":action=="fail_bounded"?"abort":"revise";
            if (!j.contains("ready_to_answer")) j["ready_to_answer"]=action=="accept";
        }
        std::string d;
        if (!common_json_contract_required_string(j, "decision", 32, d, error)) return false;
        if (d == "accept") result.decision = common_reflection_decision::accept;
        else if (d == "revise") result.decision = common_reflection_decision::revise;
        else if (d == "replan") result.decision = common_reflection_decision::replan;
        else if (d == "request_action") result.decision = common_reflection_decision::request_action;
        else if (d == "abort") result.decision = common_reflection_decision::abort;
        else { error = "unsupported reflection decision"; return false; }
        if (j.contains("ready_to_answer") && !j["ready_to_answer"].is_boolean()) { error = "ready_to_answer must be a boolean"; return false; }
        result.ready_to_answer = j.value("ready_to_answer", false);
        if (j.contains("task_outcome")) {
            if (!j["task_outcome"].is_string()) { error = "task_outcome must be a string"; return false; }
            result.task_outcome = j["task_outcome"].get<std::string>();
            if (result.task_outcome != "satisfied" && result.task_outcome != "remaining" && result.task_outcome != "blocked") {
                error = "task_outcome must be satisfied, remaining or blocked"; return false;
            }
        }
        if (!common_json_contract_optional_unit_number(j, "confidence", 0.5f, result.confidence, error) ||
                !common_json_contract_optional_string_array(j, "revision_guidance", 4, 512, result.revision_guidance, error)) return false;
        if (j.contains("work_plan") && !j["work_plan"].is_null()) {
            const auto & revision=j["work_plan"];
            if (!revision.is_object() || revision.size()!=2 || !revision.contains("reason") || !revision["reason"].is_string() ||
                    !revision.contains("phases") || !revision["phases"].is_array() || revision["phases"].empty() ||
                    revision["phases"].size()>16 || revision.dump().size()>32768) {
                error="work_plan requires a bounded reason and phases";return false;
            }
            for (const auto & phase:revision["phases"]) {
                if (!phase.is_object() || phase.size()!=4 || !phase.contains("id") || !phase["id"].is_string() ||
                        !phase.contains("title") || !phase["title"].is_string() ||
                        !phase.contains("objective") || !phase["objective"].is_string() ||
                        !phase.contains("depends_on") || !phase["depends_on"].is_array() ||
                        std::any_of(phase["depends_on"].begin(),phase["depends_on"].end(),
                            [](const auto & dependency){return !dependency.is_string();})) {
                    error="work_plan phase requires string id, title, objective and string dependencies";return false;
                }
            }
            result.work_plan=revision;
        }
        if (j.contains("phase_reviews")) {
            if (!j["phase_reviews"].is_array() || j["phase_reviews"].size()>16) {error="phase_reviews must be a bounded array";return false;}
            for (const auto & item:j["phase_reviews"]) {
                common_agent_method_phase_review phase;
                if (!common_json_contract_required_string(item,"phase_id",1024,phase.phase_id,error) ||
                    !common_json_contract_required_string(item,"status",32,phase.status,error) ||
                    !common_json_contract_required_string(item,"reason",512,phase.reason,error) ||
                    !common_json_contract_optional_string_array(item,"evidence_ids",8,1024,phase.evidence_ids,error)) return false;
                if (item.contains("next_work_kind") && !item["next_work_kind"].is_null()) {
                    if (!item["next_work_kind"].is_string() || item["next_work_kind"].get<std::string>().size()>32) {
                        error="next_work_kind must be a bounded string";return false;
                    }
                    phase.next_work_kind=item["next_work_kind"].get<std::string>();
                }
                if (item.contains("next_work_goal") && !item["next_work_goal"].is_null()) {
                    if (!item["next_work_goal"].is_string() || item["next_work_goal"].get<std::string>().size()>512) {
                        error="next_work_goal must be a bounded string";return false;
                    }
                    phase.next_work_goal=item["next_work_goal"].get<std::string>();
                }
                result.phase_reviews.push_back(std::move(phase));
            }
        }
        if (j.contains("assurance_action")) {
            if (!j["assurance_action"].is_string()) { error = "assurance_action must be a string"; return false; }
            const auto action = j["assurance_action"].get<std::string>();
            if (action == "accept") result.next_action = common_agent_reflection_next_action::accept;
            else if (action == "revise_response") result.next_action = common_agent_reflection_next_action::revise_response;
            else if (action == "revise_plan") result.next_action = common_agent_reflection_next_action::revise_plan;
            else if (action == "escalate_deliberate") result.next_action = common_agent_reflection_next_action::escalate_deliberate;
            else if (action == "escalate_research") result.next_action = common_agent_reflection_next_action::escalate_research;
            else if (action == "fail_bounded") result.next_action = common_agent_reflection_next_action::fail_bounded;
            else { error = "unsupported reflection assurance action"; return false; }
        }
        // A requested method replan with retained phase verdicts is unfinished
        // work even when a legacy reply omits the optional global outcome.
        if (result.task_outcome.empty() && result.next_action==common_agent_reflection_next_action::revise_plan &&
                (!result.work_plan.is_null() || !result.phase_reviews.empty())) result.task_outcome="remaining";
        if(j.contains("parts") && !common_agent_review_parts_from_json(j["parts"],result.parts)) {
            error="invalid bounded excerpt review";return false;
        }
        result.structured_review=j.contains("issues") || j.contains("resolved_issue_ids") || j.contains("parts") || !result.work_plan.is_null();
        if (!common_json_contract_optional_string_array(j,"advisory_notes",4,512,result.advisory_notes,error) ||
            !common_json_contract_optional_string_array(j,"resolved_issue_ids",4,64,result.resolved_issue_ids,error)) return false;
        if(j.contains("issues")) {
            if(!j["issues"].is_array() || j["issues"].size()>4) {error="issues must contain at most four blockers";return false;}
            for(const auto & item:j["issues"]) {
                common_reflection_issue issue;
                if(!common_json_contract_required_string(item,"description",512,issue.description,error) ||
                    !common_json_contract_required_string(item,"correction",512,issue.correction,error) ||
                    !common_json_contract_optional_string_array(item,"evidence_ids",8,1024,issue.evidence_ids,error)) return false;
                if(item.contains("previous_issue_id")) {
                    if(!item["previous_issue_id"].is_string() || item["previous_issue_id"].get<std::string>().size()>64) {
                        error="invalid previous_issue_id";return false;
                    }
                    issue.previous_issue_id=item["previous_issue_id"].get<std::string>();
                }
                result.issues.push_back(std::move(issue));
            }
        }
        if (j.contains("learning_hint")) {
            const auto & hint = j["learning_hint"];
            if (!hint.is_object()) { error = "invalid reflection learning hint"; return false; }
            common_reflection_learning_hint parsed;
            if (!common_json_contract_required_string(hint, "category", 64, parsed.category, error) ||
                    !common_json_contract_required_string(hint, "statement", 512, parsed.statement, error) ||
                    !common_json_contract_optional_unit_number(hint, "expected_reuse", 0.5f, parsed.expected_reuse, error)) return false;
            result.learning_hint = std::move(parsed);
        }
        std::vector<std::string> complete_ids;
        if (!parse_optional_step_ids(j, "complete", max_operations, authorized_step_ids, complete_ids, error)) return false;
        for (const auto & step_id : complete_ids) {
            common_plan_operation op;
            op.kind = common_plan_operation_kind::complete_step;
            op.step_id = step_id;
            result.proposed_plan_operations.push_back(std::move(op));
        }
        std::vector<std::string> activate_ids;
        if (!parse_optional_step_ids(j, "activate", max_operations, authorized_step_ids, activate_ids, error)) return false;
        for (const auto & step_id : activate_ids) {
            common_plan_operation op;
            op.kind = common_plan_operation_kind::activate_step;
            op.step_id = step_id;
            result.proposed_plan_operations.push_back(std::move(op));
        }
        std::vector<std::string> retry_ids;
        if (!parse_optional_step_ids(j, "retry", max_operations, authorized_step_ids, retry_ids, error)) return false;
        for (const auto & step_id : retry_ids) {
            common_plan_operation op;
            op.kind = common_plan_operation_kind::activate_step;
            op.step_id = step_id;
            result.proposed_plan_operations.push_back(std::move(op));
        }
        std::vector<std::string> reset_ids;
        if (!parse_optional_step_ids(j, "reset", max_operations, authorized_step_ids, reset_ids, error)) return false;
        for (const auto & step_id : reset_ids) {
            common_plan_operation op;
            op.kind = common_plan_operation_kind::reset_step;
            op.step_id = step_id;
            result.proposed_plan_operations.push_back(std::move(op));
        }
        if (j.contains("next_action")) {
            if (!j["next_action"].is_string()) { error = "next_action must be a string"; return false; }
            const auto action = j["next_action"].get<std::string>();
            // Count UTF-8 code points, matching JSON Schema maxLength.
            const auto characters = std::count_if(action.begin(), action.end(), [](unsigned char c) {
                return (c & 0xc0) != 0x80;
            });
            if (static_cast<size_t>(characters) > common_reflection_next_action_max_chars) {
                error = "reflection next_action exceeds " + std::to_string(common_reflection_next_action_max_chars) + " characters";
                return false;
            }
            if (!trim_reflection_text(action).empty()) {
                common_plan_operation op;
                op.kind = common_plan_operation_kind::set_next_action;
                op.value = action;
                result.proposed_plan_operations.push_back(std::move(op));
            }
        }
        if (j.contains("add_steps")) {
            if (!j["add_steps"].is_array() || j["add_steps"].size() > max_operations) { error = "too many reflection add_steps"; return false; }
            size_t generated_index = 1;
            std::set<std::string> seen_ids;
            std::optional<common_plan_step> previous_step;
            for (const auto & item : j["add_steps"]) {
                common_plan_operation op;
                if (!parse_compact_add_step(item, generated_index, seen_ids, previous_step, op, authorized_step_ids, error)) return false;
                result.proposed_plan_operations.push_back(std::move(op));
            }
        }
        if (j.contains("replace_steps")) {
            if (!j["replace_steps"].is_array() || j["replace_steps"].size() > max_operations) { error = "too many reflection replace_steps"; return false; }
            for (const auto & item : j["replace_steps"]) {
                common_plan_operation op;
                if (!parse_compact_replace_step(item, op, error, inferred_replace_step_id, authorized_step_ids)) return false;
                result.proposed_plan_operations.push_back(std::move(op));
            }
        }
        if (j.contains("operations")) {
            if (!j["operations"].is_array() || j["operations"].size() > max_operations) { error = "too many reflection operations"; return false; }
            for (const auto & item : j["operations"]) {
                if (!item.is_object() || !item.contains("kind") || !item["kind"].is_string()) { error = "invalid reflection operation"; return false; }
                common_plan_operation op;
                const auto kind = item["kind"].get<std::string>();
                if (kind == "complete_step") op.kind = common_plan_operation_kind::complete_step;
                else if (kind == "activate_step") op.kind = common_plan_operation_kind::activate_step;
                else if (kind == "reset_step") op.kind = common_plan_operation_kind::reset_step;
                else if (kind == "set_next_action") op.kind = common_plan_operation_kind::set_next_action;
                else if (kind == "add_constraint") op.kind = common_plan_operation_kind::add_constraint;
                else if (kind == "add_assumption") op.kind = common_plan_operation_kind::add_assumption;
                else if (kind == "invalidate_assumption") op.kind = common_plan_operation_kind::invalidate_assumption;
                else if (kind == "add_step") op.kind = common_plan_operation_kind::add_step;
                else if (kind == "replace_step") op.kind = common_plan_operation_kind::replace_step;
                else { error = "unsupported reflection operation"; return false; }
                op.reason_summary = item.value("reason_summary", std::string{});
                if (op.kind == common_plan_operation_kind::set_next_action) {
                    if (!item.contains("value") || !item["value"].is_string()) { error = "set_next_action requires value"; return false; }
                    op.value = item["value"].get<std::string>();
                } else if (op.kind == common_plan_operation_kind::add_constraint) {
                    if (!item.contains("constraint") || !item["constraint"].is_object()) { error = "add_constraint requires constraint"; return false; }
                    const auto & constraint = item["constraint"];
                    common_plan_constraint parsed;
                    if (!common_json_contract_required_string(constraint, "id", 128, parsed.id, error) ||
                            !common_json_contract_required_string(constraint, "description", 4096, parsed.description, error)) return false;
                    if (constraint.contains("hard") && !constraint["hard"].is_boolean()) { error = "constraint hard must be a boolean"; return false; }
                    parsed.hard = constraint.value("hard", true);
                    op.constraint = std::move(parsed);
                } else if (op.kind == common_plan_operation_kind::add_assumption) {
                    if (!item.contains("assumption") || !item["assumption"].is_object()) { error = "add_assumption requires assumption"; return false; }
                    const auto & assumption = item["assumption"];
                    common_plan_assumption parsed;
                    if (!common_json_contract_required_string(assumption, "id", 128, parsed.id, error) ||
                            !common_json_contract_required_string(assumption, "statement", 4096, parsed.statement, error) ||
                            !common_json_contract_optional_unit_number(assumption, "confidence", 0.5f, parsed.confidence, error)) return false;
                    if (assumption.contains("evidence_ids") && !assumption["evidence_ids"].is_array()) { error = "assumption evidence_ids must be an array"; return false; }
                    if (assumption.contains("evidence_ids")) parsed.evidence_ids = assumption["evidence_ids"].get<std::vector<std::string>>();
                    parsed.valid = true;
                    op.assumption = std::move(parsed);
                } else if (op.kind == common_plan_operation_kind::invalidate_assumption) {
                    if (!item.contains("target_id") || !item["target_id"].is_string() || item["target_id"].get<std::string>().empty()) { error = "invalidate_assumption requires target_id"; return false; }
                    op.target_id = item["target_id"].get<std::string>();
                } else if (op.kind == common_plan_operation_kind::add_step || op.kind == common_plan_operation_kind::replace_step) {
                    if (!item.contains("step") || !item["step"].is_object()) { error = op.kind == common_plan_operation_kind::add_step ? "add_step requires step" : "replace_step requires step"; return false; }
                    const auto & step = item["step"];
                    if (!step.contains("id") || !step.contains("title") || !step.contains("objective") || !step["id"].is_string() || !step["title"].is_string() || !step["objective"].is_string()) { error = op.kind == common_plan_operation_kind::add_step ? "invalid reflection add_step" : "invalid reflection replace_step"; return false; }
                    common_plan_step parsed;
                    parsed.id = step["id"].get<std::string>();
                    parsed.title = step["title"].get<std::string>();
                    parsed.objective = step["objective"].get<std::string>();
                    if (step.contains("depends_on") && step["depends_on"].is_array()) parsed.depends_on = step["depends_on"].get<std::vector<std::string>>();
                    if (step.contains("required_evidence") && step["required_evidence"].is_array()) parsed.required_evidence = step["required_evidence"].get<std::vector<std::string>>();
                    if (step.contains("source_memory_ids") && step["source_memory_ids"].is_array()) parsed.source_memory_ids = step["source_memory_ids"].get<std::vector<std::string>>();
                    if (step.contains("mode") && step["mode"].is_string()) {
                        const auto mode = step["mode"].get<std::string>();
                        if (mode == "tool") parsed.mode = common_plan_step_mode::tool;
                        else if (mode == "reasoning") parsed.mode = common_plan_step_mode::reasoning;
                        else if (mode == "final" || mode == "final_response") parsed.mode = common_plan_step_mode::final_response;
                    }
                    if (step.contains("tool_call") && step["tool_call"].is_object()) {
                        const auto & tool_call = step["tool_call"];
                        if (!tool_call.contains("name") || !tool_call["name"].is_string()) { error = "reflection tool_call requires name"; return false; }
                        const auto tool_name = tool_call["name"].get<std::string>();
                        const auto arguments = tool_call.contains("arguments_json") && tool_call["arguments_json"].is_string() ? tool_call["arguments_json"].get<std::string>() : std::string("{}");
                        std::string normalized_arguments;
                        if (!common_plan_normalize_tool_arguments_json(tool_name, arguments, normalized_arguments, error)) { return false; }
                        parsed.tool_call = common_plan_tool_call{tool_name, normalized_arguments};
                        parsed.selected_tool = tool_name;
                        parsed.mode = common_plan_step_mode::tool;
                    }
                    op.step = parsed;
                    if (op.kind == common_plan_operation_kind::replace_step) op.step_id = parsed.id;
                    if (item.contains("evidence_ids") && item["evidence_ids"].is_array()) op.evidence_ids = item["evidence_ids"].get<std::vector<std::string>>();
                } else {
                    if (!item.contains("step_id") || !item["step_id"].is_string()) { error = "step reflection operation requires step_id"; return false; }
                    op.step_id = item["step_id"].get<std::string>();
                }
                result.proposed_plan_operations.push_back(std::move(op));
            }
        }
        if (result.proposed_plan_operations.size() > max_operations) { error = "too many reflection operations"; return false; }
        if (!j.contains("assurance_action")) {
            if (result.decision == common_reflection_decision::revise ||
                    result.decision == common_reflection_decision::replan ||
                    result.decision == common_reflection_decision::request_action) {
                result.next_action = result.proposed_plan_operations.empty() &&
                    result.decision == common_reflection_decision::revise
                    ? common_agent_reflection_next_action::revise_response
                    : common_agent_reflection_next_action::revise_plan;
            } else if (result.decision == common_reflection_decision::abort) {
                result.next_action = common_agent_reflection_next_action::fail_bounded;
            }
        }
        if ((result.decision == common_reflection_decision::accept &&
                result.next_action != common_agent_reflection_next_action::accept) ||
                (result.ready_to_answer && result.decision != common_reflection_decision::accept) ||
                (j.contains("assurance_action") && result.decision != common_reflection_decision::accept &&
                 result.next_action == common_agent_reflection_next_action::accept)) {
            error = "reflection decision contradicts its assurance action or readiness";
            return false;
        }
        if (result.next_action == common_agent_reflection_next_action::fail_bounded) {
            if (result.task_outcome == "satisfied" || result.task_outcome == "remaining") {
                error = "fail_bounded requires a blocked outcome; use revise_plan for supported remaining work";
                return false;
            }
            for (const auto & op : result.proposed_plan_operations) {
                if (op.kind != common_plan_operation_kind::set_next_action &&
                        op.kind != common_plan_operation_kind::complete_step) {
                    error = "fail_bounded cannot also mutate or execute plan steps";
                    return false;
                }
            }
        }
        if(result.revision_guidance.empty() && result.decision!=common_reflection_decision::accept)
            for(const auto & issue:result.issues) result.revision_guidance.push_back(issue.correction);
        error.clear();
        return true;
    } catch (const std::exception &) {
        error = "malformed reflection JSON";
        return false;
    }
}

bool common_reflection_parse_compact_dsl(
        const std::string & text,
        common_reflection_result & result,
        std::string & error,
        const std::string & inferred_replace_step_id,
        size_t max_operations,
        const std::string & inferred_replace_tool_name,
        const std::string & inferred_retry_step_id,
        const std::vector<common_chat_tool> & tools,
        const std::vector<std::pair<std::string, std::string>> & retry_step_choices) {
    using json = nlohmann::json;
    json normalized = json::object();
    json guidance = json::array();
    json complete = json::array();
    json activate = json::array();
    json reset = json::array();
    json retry = json::array();
    json additions = json::array();
    json replacements = json::array();
    json operations = json::array();
    std::string review_text = text;
    const std::vector<std::pair<std::string, std::string>> assessments = {
        {"reflect supported", "reflect action accept"},
        {"reflect incorrect", "reflect action revise_response"},
        {"reflect missing", "reflect action revise_plan"},
    };
    for (const auto & assessment : assessments) {
        if (review_text.compare(0, assessment.first.size(), assessment.first) == 0 &&
                (review_text.size() == assessment.first.size() || review_text[assessment.first.size()] == '\n')) {
            review_text.replace(0, assessment.first.size(), assessment.second);
            break;
        }
    }
    std::istringstream input(split_outline_directives(review_text));
    std::string line;
    bool have_decision = false;
    size_t operation_count = 0;
    size_t line_number = 0;
    bool phase_fields_open = false;
    std::string repair_arguments;
    while (std::getline(input, line)) {
        ++line_number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = trim_reflection_text(line);
        if (line.empty()) continue;
        const bool follows_phase = phase_fields_open;
        phase_fields_open = false;
        // A bounded quoted explanation following guidance is the same advisory
        // text, never an operation. Unrelated prose still fails the contract.
        if (have_decision && !guidance.empty() && line.front()=='"' &&
                normalized.value("assurance_action",std::string{})!="accept" &&
                normalized.value("decision",std::string{})!="accept") {
            std::string explanation;
            if (!parse_reflection_quoted_string(line,explanation,error)) return false;
            guidance.push_back(std::move(explanation));
            if (guidance.size()>4) {error="reflection DSL guidance is limited to four entries";return false;}
            continue;
        }
        if (!have_decision && line.rfind("reflect action ",0)==0) {
            normalized["assurance_action"]=trim_reflection_text(line.substr(15));
            have_decision=true;
            continue;
        }
        if (!have_decision) {
            std::string decision;
            if (line.rfind("reflect decision=", 0) == 0) {
                decision = trim_reflection_text(line.substr(std::string("reflect decision=").size()));
            } else if (line.rfind("reflect ", 0) == 0) {
                const std::string command = trim_reflection_text(line.substr(8));
                const auto space = command.find_first_of(" \t");
                const std::string verb = command.substr(0, space);
                const std::string argument = space == std::string::npos
                    ? std::string{} : trim_reflection_text(command.substr(space + 1));
                if (verb == "retry") {
                    if (!argument.empty()) {
                        if (argument.find_first_of(" \t") != std::string::npos) {
                            error = "reflection retry accepts one choice";
                            return false;
                        }
                        const auto choice = std::find_if(retry_step_choices.begin(), retry_step_choices.end(),
                            [&](const auto & item) { return item.first == argument; });
                        if (choice != retry_step_choices.end()) {
                            retry.push_back(choice->second);
                        } else if (!retry_step_choices.empty() && std::none_of(
                                retry_step_choices.begin(), retry_step_choices.end(),
                                [&](const auto & item) { return item.second == argument; })) {
                            error = "reflection retry must select a listed failed step";
                            return false;
                        } else {
                            retry.push_back(argument);
                        }
                    } else if (!inferred_retry_step_id.empty()) {
                        retry.push_back(inferred_retry_step_id);
                    } else {
                        error = "reflection retry requires a host-bound step or one choice";
                        return false;
                    }
                    decision = "revise";
                } else {
                    if (!argument.empty()) {
                        error = "reflection decision does not accept an argument";
                        return false;
                    }
                    decision = verb;
                }
            } else {
                error = "reflection DSL must start with a reflect decision";
                return false;
            }
            if (decision.find_first_of(" \t") != std::string::npos ||
                    (decision != "accept" && decision != "revise" && decision != "abort")) {
                error = "reflection DSL decision must be accept, revise, or abort";
                return false;
            }
            normalized["decision"] = decision;
            if (!inferred_replace_tool_name.empty() && decision != "revise") {
                error = "host-bound argument repair requires reflect revise";
                return false;
            }
            have_decision = true;
            continue;
        }
        if (!inferred_replace_tool_name.empty()) {
            repair_arguments += line + "\n";
            continue;
        }
        const auto separator = line.find(" | ");
        if (line.rfind("replace ", 0) == 0 && separator != std::string::npos) {
            const std::string target = trim_reflection_text(line.substr(7, separator - 7));
            if (!inferred_replace_step_id.empty() && !replacements.empty()) {
                error = "only one replace line is allowed for the host-bound reflection target";
                return false;
            }
            json replacement = json::object();
            if (!target.empty()) replacement["step_id"] = target;
            json tool;
            if (!parse_reflection_dsl_tool(line.substr(separator + 3), tool, error)) return false;
            replacement.update(tool);
            replacements.push_back(std::move(replacement));
            if (replacements.size() > (inferred_replace_step_id.empty() ? 2U : 1U)) {
                error = "too many reflection DSL replace lines";
                return false;
            }
            ++operation_count;
            if (operation_count > max_operations) {
                error = "too many reflection DSL operations";
                return false;
            }
            continue;
        }
        if (line.rfind("add", 0) == 0 && separator != std::string::npos &&
                trim_reflection_text(line.substr(3, separator - 3)).empty()) {
            json addition;
            if (!parse_reflection_dsl_tool(line.substr(separator + 3), addition, error)) return false;
            additions.push_back(std::move(addition));
            if (additions.size() > 2) {
                error = "too many reflection DSL add lines";
                return false;
            }
            ++operation_count;
            if (operation_count > max_operations) {
                error = "too many reflection DSL operations";
                return false;
            }
            continue;
        }
        const auto boundary = line.find_first_of(" \t=:");
        std::string verb = line.substr(0, boundary);
        std::transform(verb.begin(),verb.end(),verb.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        const std::string argument = boundary == std::string::npos ? std::string{} : trim_reflection_text(line.substr(boundary + 1));
        if (verb == "complete" || verb == "activate" || verb == "reset" || verb == "retry") {
            if (argument.empty() || argument.find_first_of(" \t") != std::string::npos) {
                error = "reflection DSL " + verb + " requires exactly one step choice";
                return false;
            }
            std::string step_id = argument;
            if (verb == "retry" && !retry_step_choices.empty()) {
                const auto choice = std::find_if(retry_step_choices.begin(), retry_step_choices.end(),
                    [&](const auto & item) { return item.first == argument; });
                if (choice != retry_step_choices.end()) {
                    step_id = choice->second;
                } else if (std::none_of(retry_step_choices.begin(), retry_step_choices.end(),
                        [&](const auto & item) { return item.second == argument; })) {
                    error = "reflection retry must select a listed failed step";
                    return false;
                }
            }
            (verb == "complete" ? complete : verb == "activate" ? activate : verb == "reset" ? reset : retry).push_back(step_id);
            if (complete.size() > 2 || activate.size() > 2 || reset.size() > 2 || retry.size() > 2) {
                error = "reflection DSL step-id lists are limited to two entries";
                return false;
            }
            ++operation_count;
        } else if (verb == "next_work_kind" || verb == "next_work_goal") {
            if (!follows_phase || !normalized.contains("phase_reviews")) {
                error = "phase continuation fields require an immediately preceding phase";
                return false;
            }
            json fields;
            if (!parse_reflection_dsl_fields(line,fields,error)) return false;
            auto & phase=normalized["phase_reviews"].back();
            for (const auto & field:fields.items()) {
                if ((field.key()!="next_work_kind" && field.key()!="next_work_goal") || phase.contains(field.key())) {
                    error="invalid or duplicate phase continuation field: "+field.key();return false;
                }
                phase[field.key()]=field.value();
            }
            phase_fields_open=true;
        } else if (verb == "phase") {
            json fields;
            if (!parse_reflection_dsl_fields(argument,fields,error)) {
                error = "phase DSL line " + std::to_string(line_number) + ": " + error +
                    "; use key=value fields, including evidence_ids=[]";
                return false;
            }
            if (!normalized.contains("phase_reviews")) normalized["phase_reviews"]=json::array();
            normalized["phase_reviews"].push_back(std::move(fields));
            phase_fields_open=true;
        } else if (verb == "part") {
            json fields;
            if(!parse_reflection_dsl_fields(argument,fields,error)) return false;
            if(!normalized.contains("parts")) normalized["parts"]=json::array();
            normalized["parts"].push_back(std::move(fields));
        } else if (verb == "issue") {
            json fields;
            if(!parse_reflection_dsl_fields(argument,fields,error)) return false;
            if(!normalized.contains("issues")) normalized["issues"]=json::array();
            normalized["issues"].push_back(std::move(fields));
        } else if (verb == "resolved" || verb == "advisory") {
            std::string value;
            if(!parse_reflection_quoted_string(argument,value,error)) return false;
            const std::string key=verb=="resolved" ? "resolved_issue_ids" : "advisory_notes";
            if(!normalized.contains(key)) normalized[key]=json::array();
            normalized[key].push_back(value);
        } else if (verb == "guidance" || verb == "revision_guidance" || verb == "next_action") {
            std::string value;
            if (!argument.empty() && argument.front()=='"') {
                if (!parse_reflection_quoted_string(argument,value,error)) return false;
            } else if (!argument.empty()) value=argument;
            else {error="reflection DSL guidance requires text";return false;}
            if (verb == "next_action") normalized["next_action"] = value;
            else guidance.push_back(value);
            if (guidance.size() > 4) {
                error = "reflection DSL guidance is limited to four entries";
                return false;
            }
        } else if (verb == "assurance_action") {
            static const std::set<std::string> allowed_actions = {
                "accept", "revise_response", "revise_plan", "escalate_deliberate",
                "escalate_research", "fail_bounded",
            };
            if (!allowed_actions.count(argument)) {
                error = "reflection DSL assurance_action is unsupported";
                return false;
            }
            normalized[verb] = argument;
        } else if (verb == "work_plan" || verb == "work_phase") {
            json fields;
            if (!parse_reflection_dsl_fields(argument, fields, error)) return false;
            if (!normalized.contains("work_plan")) normalized["work_plan"]={{"phases",json::array()}};
            if (verb=="work_plan") {
                if (fields.size()!=1 || !fields.contains("reason") || normalized["work_plan"].contains("reason")) {
                    error="work_plan requires one reason";return false;
                }
                normalized["work_plan"]["reason"]=fields["reason"];
            } else {
                auto & phases=normalized["work_plan"]["phases"];
                if (phases.size()>=16) {error="too many work phases";return false;}
                phases.push_back(std::move(fields));
            }
        } else if (verb == "learning_hint") {
            json fields;
            if (!parse_reflection_dsl_fields(argument, fields, error)) return false;
            normalized[verb] = std::move(fields);
        } else if (verb == "add_constraint" || verb == "add_assumption") {
            json fields;
            if (!parse_reflection_dsl_fields(argument, fields, error)) return false;
            operations.push_back({
                {"kind", verb},
                {verb == "add_constraint" ? "constraint" : "assumption", std::move(fields)},
            });
            ++operation_count;
        } else if (verb == "invalidate_assumption") {
            if (argument.empty() || argument.find_first_of(" \t") != std::string::npos) {
                error = "reflection DSL invalidate_assumption requires exactly one target id";
                return false;
            }
            operations.push_back({{"kind", verb}, {"target_id", argument}});
            ++operation_count;
        } else if (verb == "task_outcome") {
            if (normalized.contains(verb)) { error = "reflection DSL requires a single task_outcome"; return false; }
            if (argument != "satisfied" && argument != "remaining" && argument != "blocked") {
                error = "reflection DSL task_outcome must be satisfied, remaining or blocked"; return false;
            }
            normalized[verb] = argument;
        } else if (verb == "ready_to_answer") {
            if (argument != "true" && argument != "false") {
                error = "reflection DSL ready_to_answer must be true or false";
                return false;
            }
            normalized[verb] = argument == "true";
        } else if (verb == "confidence") {
            const auto parsed = json::parse(argument, nullptr, false);
            if (!parsed.is_number() || parsed.get<double>() < 0.0 || parsed.get<double>() > 1.0) {
                error = "reflection DSL confidence must be a number from 0 to 1";
                return false;
            }
            normalized[verb] = parsed;
        } else {
            error = "unsupported reflection DSL line " + std::to_string(line_number) + ": " + verb;
            return false;
        }
        if (operation_count > max_operations) {
            error = "too many reflection DSL operations";
            return false;
        }
    }
    if (!have_decision) {
        error = "reflection DSL is missing its decision line";
        return false;
    }
    if (!inferred_replace_tool_name.empty()) {
        if (repair_arguments.empty()) {
            error = "host-bound reflection repair is missing argument fields";
            return false;
        }
        common_agent_tool_call call;
        const std::string action = "open! " + inferred_replace_tool_name + "\n" + repair_arguments;
        if (!common_parse_model_tool_call(
                common_agent_tool_output_format::compact_dsl, action, tools, call, error)) return false;
        if (call.name != inferred_replace_tool_name) {
            error = "host-bound reflection repair changed the registered tool";
            return false;
        }
        const auto arguments = json::parse(call.arguments_json, nullptr, false);
        if (!arguments.is_object()) {
            error = "host-bound reflection repair arguments must be an object";
            return false;
        }
        normalized["replace_steps"] = json::array({{{"tool", call.name}, {"args", arguments}}});
        return common_reflection_parse_json(
            normalized.dump(), result, error, max_operations, inferred_replace_step_id);
    }
    if (!guidance.empty()) normalized["revision_guidance"] = std::move(guidance);
    if (!complete.empty()) normalized["complete"] = std::move(complete);
    if (!activate.empty()) normalized["activate"] = std::move(activate);
    if (!reset.empty()) normalized["reset"] = std::move(reset);
    // Model-written IDs keep the canonical length limit. An explicit host
    // choice is an opaque plan identity and may be longer; validate a local
    // alias, then restore that exact authorized identity in the result.
    std::vector<std::pair<size_t, std::string>> bound_retries;
    const auto retry_offset = normalized.value("complete", json::array()).size() + normalized.value("activate", json::array()).size();
    for (size_t index = 0; index < retry.size(); ++index) {
        auto & item = retry[index];
        if (!item.is_string()) continue;
        const auto target = item.get<std::string>();
        const bool host_bound = (!inferred_retry_step_id.empty() && target == inferred_retry_step_id) ||
            std::any_of(retry_step_choices.begin(), retry_step_choices.end(),
                [&](const auto & choice) { return choice.second == target; });
        if (target.size() <= 64 || !host_bound) continue;
        const auto alias = "host-retry-" + std::to_string(retry_offset + index);
        bound_retries.emplace_back(retry_offset + index, target);
        item = alias;
    }
    if (!retry.empty()) normalized["retry"] = std::move(retry);
    if (!additions.empty()) normalized["add_steps"] = std::move(additions);
    if (!replacements.empty()) normalized["replace_steps"] = std::move(replacements);
    if (!operations.empty()) normalized["operations"] = std::move(operations);
    if (!common_reflection_parse_json(
            normalized.dump(), result, error, max_operations, inferred_replace_step_id)) return false;
    for (const auto & bound : bound_retries) {
        if (bound.first >= result.proposed_plan_operations.size()) { error = "host retry projection lost its operation"; return false; }
        auto & operation = result.proposed_plan_operations[bound.first];
        if (operation.kind != common_plan_operation_kind::activate_step || operation.step_id != "host-retry-" + std::to_string(bound.first)) {
            error = "host retry projection changed operation ordering"; return false;
        }
        operation.step_id = bound.second;
    }
    return true;
}

std::string common_reflection_review_grammar() {
    return R"gbnf(root ::= (stop | ("reflect action accept" | revision) ("\ntask_outcome " ("satisfied" | "remaining" | "blocked"))?) followup{0,24}
stop ::= "reflect action fail_bounded" "\ntask_outcome blocked" ("\nguidance " text | issue)
revision ::= "reflect action " action ("\nguidance " text | issue)?
followup ::= "\nresolved " text | "\nadvisory " text | issue | phase | work-plan | part
part ::= "\npart observation_id=" text " excerpt=" text " status=" part-status " reason=" text " evidence_ids=[" (text (", " text){0,7})? "]"
part-status ::= "\"reviewed\"" | "\"requires_work\"" | "\"unreviewed\""
phase ::= "\nphase phase_id=" text " status=" text " reason=" text (" evidence_ids=[" (text (", " text){0,7})? "]")? (phase-separator "next_work_kind=" work-kind phase-separator "next_work_goal=" text)?
phase-separator ::= " " | "\n"
work-plan ::= "\nwork_plan reason=" text work-phase{1,16}
work-phase ::= phase-separator "work_phase id=" text " title=" text " objective=" text " depends_on=[" (text (", " text){0,15})? "]"
work-kind ::= "\"workflow\"" | "\"inspect_source\"" | "\"external_lookup\"" | "\"reason\""
issue ::= "\nissue description=" text " correction=" text (" previous_issue_id=" text)? (" evidence_ids=[" text (", " text){0,7} "]")?
action ::= "revise_response" | "revise_plan" | "escalate_deliberate" | "escalate_research"
text ::= "\"" character{1,512} "\""
character ::= [^"\\\n\r] | "\\" ["\\/bfnrt]
)gbnf";
}

std::string common_reflection_review_grammar(const std::vector<std::string> & excerpt_handles,
        const std::vector<std::string> & issue_ids) {
    auto grammar = common_reflection_review_grammar();
    if (excerpt_handles.empty()) {
        const auto choice = grammar.find(" | part\n");
        grammar.erase(choice, 7);
    } else {
        const auto field = grammar.find("observation_id=\" text");
        grammar.replace(field, std::string("observation_id=\" text").size(), "observation_id=\" excerpt-handle");
        grammar += "excerpt-handle ::= ";
        for (size_t i = 0; i < excerpt_handles.size(); ++i) {
            if (i) grammar += " | ";
            grammar += nlohmann::ordered_json(nlohmann::ordered_json(excerpt_handles[i]).dump()).dump();
        }
        grammar += "\n";
    }
    const std::string resolved = R"("\nresolved " text)";
    const std::string previous = R"((" previous_issue_id=" text)?)";
    if (issue_ids.empty()) {
        grammar.erase(grammar.find(resolved), resolved.size() + 3);
        grammar.erase(grammar.find(previous), previous.size());
    } else {
        grammar.replace(grammar.find(resolved), resolved.size(), R"("\nresolved " issue-id)");
        grammar.replace(grammar.find(previous), previous.size(), R"((" previous_issue_id=" issue-id)?)");
        grammar += "issue-id ::= ";
        for (size_t i = 0; i < issue_ids.size(); ++i) {
            if (i) grammar += " | ";
            grammar += nlohmann::ordered_json(nlohmann::ordered_json(issue_ids[i]).dump()).dump();
        }
        grammar += "\n";
    }
    return grammar;
}

// Completion claims in a stop response may only repeat host-verified work.
// Normalize them before any plan operations can be applied.
bool common_reflection_validate_bounded_stop(common_reflection_result & result,
        const common_plan_state & plan, std::string & error) {
    error.clear();
    if (result.next_action != common_agent_reflection_next_action::fail_bounded &&
            result.decision != common_reflection_decision::abort) return true;
    for (const auto & op : result.proposed_plan_operations) {
        if (op.kind == common_plan_operation_kind::set_next_action) continue;
        const auto found = std::find_if(plan.steps.begin(), plan.steps.end(), [&](const auto & step) {
            return op.step_id && step.id == *op.step_id;
        });
        if (op.kind != common_plan_operation_kind::complete_step || found == plan.steps.end() ||
                found->status != common_plan_step_status::completed) {
            error = "blocked reflection may only repeat completion of an already completed host step";
            return false;
        }
    }
    result.proposed_plan_operations.erase(std::remove_if(result.proposed_plan_operations.begin(),
        result.proposed_plan_operations.end(), [](const auto & op) {
            return op.kind == common_plan_operation_kind::complete_step;
        }), result.proposed_plan_operations.end());
    return true;
}
