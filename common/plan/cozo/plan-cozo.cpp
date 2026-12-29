#include "plan/plan-workflow-binding.h"
#include "plan/plan-workflow-call.h"
#include "plan/cozo/plan-cozo.h"
#include "plan/plan-workflow-verification.h"
#include "plan/plan-resource-provenance-json.h"
#include <stdexcept>
#include "plan/cozo/plan-cozo-schema.h"
#include <nlohmann/json.hpp>
extern "C" {
#include <cozo_c.h>
}
using json = nlohmann::ordered_json;
static std::string scope_name(common_plan_scope v) { return v == common_plan_scope::session ? "session" : v == common_plan_scope::project ? "project" : v == common_plan_scope::global ? "global" : "turn"; }
static common_plan_scope parse_scope(const std::string & v) { return v == "session" ? common_plan_scope::session : v == "project" ? common_plan_scope::project : v == "global" ? common_plan_scope::global : common_plan_scope::turn; }
static std::string kind_name(common_plan_kind v) { return v == common_plan_kind::blueprint ? "blueprint" : v == common_plan_kind::workflow ? "workflow" : "task"; }
static common_plan_kind parse_kind(const std::string & v) { return v == "blueprint" ? common_plan_kind::blueprint : v == "workflow" ? common_plan_kind::workflow : common_plan_kind::task; }
static std::string workflow_policy_name(common_plan_workflow_policy v) { return v == common_plan_workflow_policy::required ? "required" : "preferred"; }
static common_plan_workflow_policy parse_workflow_policy(const std::string & v) { return v == "required" ? common_plan_workflow_policy::required : common_plan_workflow_policy::preferred; }
static std::string status_name(common_plan_status v) { switch(v) { case common_plan_status::proposed:return "proposed"; case common_plan_status::active:return "active"; case common_plan_status::completed:return "completed"; case common_plan_status::blocked:return "blocked"; case common_plan_status::failed:return "failed"; default:return "cancelled"; } }
static common_plan_status parse_status(const std::string & v) { if(v=="active")return common_plan_status::active; if(v=="completed")return common_plan_status::completed; if(v=="blocked")return common_plan_status::blocked; if(v=="failed")return common_plan_status::failed; if(v=="cancelled")return common_plan_status::cancelled; return common_plan_status::proposed; }
static std::string step_status_name(common_plan_step_status v) { switch(v) { case common_plan_step_status::pending:return "pending"; case common_plan_step_status::active:return "active"; case common_plan_step_status::completed:return "completed"; case common_plan_step_status::blocked:return "blocked"; case common_plan_step_status::skipped:return "skipped"; default:return "failed"; } }
static common_plan_step_status parse_step_status(const std::string & v) { if(v=="active")return common_plan_step_status::active; if(v=="completed")return common_plan_step_status::completed; if(v=="blocked")return common_plan_step_status::blocked; if(v=="skipped")return common_plan_step_status::skipped; if(v=="failed")return common_plan_step_status::failed; return common_plan_step_status::pending; }
static std::string step_mode_name(common_plan_step_mode v) { return v == common_plan_step_mode::tool ? "tool" : v == common_plan_step_mode::reasoning ? "reasoning" : v == common_plan_step_mode::artifact_compose ? "artifact_compose" : "final_response"; }
static common_plan_step_mode parse_step_mode(const std::string & v) { return v == "tool" ? common_plan_step_mode::tool : v == "reasoning" ? common_plan_step_mode::reasoning : v == "artifact_compose" ? common_plan_step_mode::artifact_compose : common_plan_step_mode::final_response; }
static json serialize_resource_ref(const common_runtime_resource_ref & resource) {
    json value = {
        {"uri", resource.uri},
        {"name", resource.name},
        {"description", resource.description},
        {"mime_type", resource.mime_type},
        {"size_bytes", resource.size_bytes},
        {"scope", common_runtime_resource_scope_name(resource.scope)},
        {"metadata", {
            {"purpose", resource.metadata.purpose},
            {"content_summary", resource.metadata.content_summary},
            {"usage_hint", resource.metadata.usage_hint},
            {"limitations", resource.metadata.limitations},
            {"keywords", resource.metadata.keywords},
            {"entities", resource.metadata.entities},
        }},
    };
    common_plan_resource_provenance_to_json(resource,value);
    return value;
}

static common_runtime_resource_ref parse_resource_ref(const json & value) {
    common_runtime_resource_ref resource;
    resource.uri = value.value("uri", std::string{});
    resource.name = value.value("name", std::string{});
    resource.description = value.value("description", std::string{});
    resource.mime_type = value.value("mime_type", std::string{});
    resource.size_bytes = value.value("size_bytes", size_t(0));
    const auto scope_name = value.value("scope", std::string("turn"));
    resource.scope = scope_name == "session" ? common_runtime_resource_scope::session :
        scope_name == "project" ? common_runtime_resource_scope::project :
        common_runtime_resource_scope::turn;
    if (value.contains("metadata") && value["metadata"].is_object()) {
        const auto & metadata = value["metadata"];
        resource.metadata.purpose = metadata.value("purpose", std::string{});
        resource.metadata.content_summary = metadata.value("content_summary", std::string{});
        resource.metadata.usage_hint = metadata.value("usage_hint", std::string{});
        resource.metadata.limitations = metadata.value("limitations", std::string{});
        resource.metadata.keywords = metadata.value("keywords", std::vector<std::string>{});
        resource.metadata.entities = metadata.value("entities", std::vector<std::string>{});
    }
    common_plan_resource_provenance_from_json(value,resource);
    return resource;
}

static json serialize_workflow_definition(const common_plan_workflow_definition & definition) {
    json value = {{"workflow_ref", definition.workflow_ref}, {"workflow_revision", definition.workflow_revision},
        {"family", definition.family}, {"graph_revision", definition.graph_revision},
        {"allowed_tools", definition.allowed_tools}, {"required_capabilities", definition.required_capabilities},
        {"optional_capabilities", definition.optional_capabilities}, {"required_context", definition.required_context},
        {"continuation_workflow_targets", definition.continuation_workflow_targets}};
    if (!definition.continuation_links.empty()) {
        value["continuation_links"] = json::array();
        for (const auto & link : definition.continuation_links) {
            json item = {{"workflow_ref", link.target_workflow_ref}, {"workflow_revision", link.target_workflow_revision}, {"bindings", json::array()}};
            if (link.optional) item["optional"] = true;
            if (link.returns_to_caller) item["returns_to_caller"] = true;
            if (!link.return_state.empty()) item["return_state"] = link.return_state;
            if (link.max_uses) item["max_uses"] = link.max_uses;
            if (!link.source_transition_id.empty()) item["from_transition"] = link.source_transition_id;
            if (!link.source_terminal_state.empty()) item["from_terminal_state"] = link.source_terminal_state;
            for (const auto & binding : link.argument_bindings) {
                json binding_json = {{"transition", binding.target_transition_id},
                    {"tool", binding.target_tool_name}, {"target", binding.target_json_pointer},
                    {"source", binding.source_json_pointer}, {"required", binding.required}};
                if (!binding.source_transition_id.empty()) binding_json["from_transition"] = binding.source_transition_id;
                if (!binding.candidate_id_json_pointer.empty()) binding_json["candidate_id"] = binding.candidate_id_json_pointer;
                item["bindings"].push_back(std::move(binding_json));
            }
            value["continuation_links"].push_back(std::move(item));
        }
    }
    common_plan_workflow_grounding_to_json(definition, value);
    if (definition.resource_read_policy == common_plan_workflow_resource_read_policy::chunked) {
        value["resource_read_policy"] = "chunked";
    }
    if (!definition.transitions.empty()) {
        value["start_state"] = definition.start_state; value["terminal_states"] = definition.terminal_states;
        value["transitions"] = json::array();
        for (const auto & transition : definition.transitions) {
            json item = {
                {"id", transition.id}, {"from", transition.from_state}, {"to", transition.to_state},
                {"kind", transition.kind == common_plan_workflow_transition_kind::model_choice ? "model_choice" : transition.kind == common_plan_workflow_transition_kind::artifact_compose ? "artifact_compose" : "tool"},
                {"model_supplies_arguments", transition.model_supplies_arguments},
                {"optional_availability", transition.optional_availability},
                {"failure_terminal_state", transition.failure_terminal_state},
                {"handled_http_statuses", transition.handled_http_statuses},
                {"model_instruction", transition.model_instruction},
                {"model_argument_fields", transition.model_argument_fields},
                {"artifact_profile_ref", transition.artifact_profile_ref},
                {"artifact_profile_revision", transition.artifact_profile_revision},
                {"artifact_section_id", transition.artifact_section_id},
                {"artifact_profile_json", transition.artifact_profile_json},
                {"tool", transition.tool_name}, {"arguments", transition.arguments_template_json},
                {"candidates", transition.candidate_json_pointer}, {"candidate_id", transition.candidate_id_json_pointer},
                {"cost", transition.cost},
                {"optional", transition.optional}, {"max_pages", transition.max_pages}};
            if (transition.review_only) item["review_only"] = true;
            if (transition.review_mutation_allowed) item["review_mutation_allowed"] = true;
            if (!transition.choices.empty()) {
                item["choices"] = json::array();
                for (const auto & choice : transition.choices) {
                    item["choices"].push_back({{"id", choice.id}, {"description", choice.description},
                        {"to", choice.to_state}, {"requires", choice.required_observation_json_pointers},
                        {"max_uses", choice.max_uses}, {"request_pattern", choice.request_pattern}});
                }
            }
            if (!transition.argument_bindings.empty()) {
                item["bindings"] = json::array();
                for (const auto & binding : transition.argument_bindings) {
                    item["bindings"].push_back({{"target", binding.target_json_pointer},
                        {"from", binding.source_transition_id}, {"source", binding.source_json_pointer},
                        {"required", binding.required}});
                }
            }
            value["transitions"].push_back(std::move(item));
        }
    }
    return value;
}

static common_plan_workflow_definition parse_workflow_definition(const json & definition) {
    common_plan_workflow_definition value;
    std::string grounding_error;
    if (!common_plan_workflow_grounding_from_json(definition, value, grounding_error)) throw std::runtime_error(grounding_error);
    value.workflow_ref=definition.value("workflow_ref",std::string{}); value.workflow_revision=definition.value("workflow_revision",std::string{});
    value.family=definition.value("family",std::string{}); value.graph_revision=definition.value("graph_revision",std::string{});
    value.allowed_tools=definition.value("allowed_tools",std::vector<std::string>{}); value.required_capabilities=definition.value("required_capabilities",std::vector<std::string>{});
    value.optional_capabilities=definition.value("optional_capabilities",std::vector<std::string>{}); value.required_context=definition.value("required_context",std::vector<std::string>{});
    value.continuation_workflow_targets=definition.value("continuation_workflow_targets",std::vector<std::string>{});
    for (const auto & item : definition.value("continuation_links", json::array())) {
        common_plan_workflow_continuation_link link;
        link.target_workflow_ref = item.value("workflow_ref", std::string{});
        link.source_transition_id = item.value("from_transition", std::string{});
        link.source_terminal_state = item.value("from_terminal_state", std::string{});
        link.target_workflow_revision = item.value("workflow_revision", std::string{});
        link.optional = item.value("optional", false);
        link.returns_to_caller = item.value("returns_to_caller", false);
        link.return_state = item.value("return_state", std::string{});
        link.max_uses = item.value("max_uses", size_t{0});
        for (const auto & binding : item.value("bindings", json::array())) link.argument_bindings.push_back({
            binding.value("transition", std::string{}),
            binding.value("tool", std::string{}), binding.value("target", std::string{}),
            binding.value("source", std::string{}), binding.value("required", true),
            binding.value("from_transition", std::string{}), binding.value("candidate_id", std::string{})});
        value.continuation_links.push_back(std::move(link));
    }
    if (definition.value("resource_read_policy", std::string("single_range")) == "chunked") value.resource_read_policy=common_plan_workflow_resource_read_policy::chunked;
    value.start_state=definition.value("start_state",std::string{}); value.terminal_states=definition.value("terminal_states",std::vector<std::string>{});
    for (const auto & item : definition.value("transitions",json::array())) {
        common_plan_workflow_transition transition;
        transition.id = item.value("id", std::string{});
        transition.from_state = item.value("from", std::string{});
        transition.to_state = item.value("to", std::string{});
        const auto transition_kind = item.value("kind", std::string("tool"));
        transition.kind = transition_kind == "model_choice" ? common_plan_workflow_transition_kind::model_choice :
            transition_kind == "artifact_compose" ? common_plan_workflow_transition_kind::artifact_compose : common_plan_workflow_transition_kind::tool;
        transition.tool_name = item.value("tool", std::string{});
        transition.arguments_template_json = item.value("arguments", std::string("{}"));
        transition.candidate_json_pointer = item.value("candidates", std::string{});
        transition.cost = item.value("cost", 1.0f);
        transition.candidate_id_json_pointer = item.value("candidate_id", std::string("/id"));
        transition.model_supplies_arguments = item.value("model_supplies_arguments", false);
        transition.optional_availability = item.value("optional_availability", false);
        transition.review_only = item.value("review_only", false);
        transition.review_mutation_allowed = item.value("review_mutation_allowed", false);
        transition.failure_terminal_state = item.value("failure_terminal_state", std::string{});
        transition.handled_http_statuses = item.value("handled_http_statuses", std::vector<int>{});
        transition.model_instruction = item.value("model_instruction", std::string{});
        transition.model_argument_fields = item.value("model_argument_fields", std::vector<std::string>{});
        transition.artifact_profile_ref = item.value("artifact_profile_ref", std::string{});
        transition.artifact_profile_revision = item.value("artifact_profile_revision", std::string{});
        transition.artifact_section_id = item.value("artifact_section_id", std::string{});
        transition.artifact_profile_json = item.value("artifact_profile_json", std::string{});
        transition.optional = item.value("optional", false);
        transition.max_pages = item.value("max_pages", uint8_t{0});
        for (const auto & choice_json : item.value("choices", json::array())) {
            common_plan_workflow_transition::choice choice;
            choice.id = choice_json.value("id", std::string{});
            choice.description = choice_json.value("description", std::string{});
            choice.to_state = choice_json.value("to", std::string{});
            choice.required_observation_json_pointers = choice_json.value("requires", std::vector<std::string>{});
            choice.max_uses = choice_json.value("max_uses", size_t(0));
            choice.request_pattern = choice_json.value("request_pattern", std::string{});
            transition.choices.push_back(std::move(choice));
        }
        for (const auto & binding_json : item.value("bindings", json::array())) {
            transition.argument_bindings.push_back({
                binding_json.value("target", std::string{}),
                binding_json.value("from", std::string{}),
                binding_json.value("source", std::string{}),
                binding_json.value("required", true)});
        }
        value.transitions.push_back(std::move(transition));
    }
    return value;
}

static json serialize(const common_plan_state & p) { json steps=json::array(), observations=json::array(), constraints=json::array(), assumptions=json::array(), bindings=json::array(); for(const auto & s:p.steps) { json step={{"id",s.id},{"title",s.title},{"objective",s.objective},{"intended_contribution",s.intended_contribution},{"mode",step_mode_name(common_plan_step_effective_mode(s))},{"status",step_status_name(s.status)},{"depends_on",s.depends_on},{"blocked_by",s.blocked_by},{"required_evidence",s.required_evidence},{"source_memory_ids",s.source_memory_ids},{"optional",s.optional},{"generated_from_memory",s.generated_from_memory},{"created_at",s.created_at},{"updated_at",s.updated_at}}; if(s.selected_tool)step["selected_tool"]=*s.selected_tool; if(s.result_summary)step["result_summary"]=*s.result_summary; if(s.semantic_alias)step["semantic_alias"]=*s.semantic_alias; if(s.method_phase_id)step["method_phase_id"]=*s.method_phase_id; if(s.method_turn_id)step["method_turn_id"]=*s.method_turn_id; if(s.artifact_binding)step["artifact_binding"]={{"transition_id",s.artifact_binding->transition_id},{"profile_ref",s.artifact_binding->profile_ref},{"profile_revision",s.artifact_binding->profile_revision},{"section_id",s.artifact_binding->section_id},{"snapshot_id",s.artifact_binding->snapshot_id}}; if(s.tool_call)step["tool_call"]={{"name",s.tool_call->name},{"arguments_json",s.tool_call->arguments_json}}; if(s.tool_call)common_plan_tool_result_requirement_to_json(*s.tool_call,step["tool_call"]); steps.push_back(std::move(step)); } for(const auto & binding:p.workflow_bindings) bindings.push_back(common_plan_workflow_binding_to_json(binding)); for(const auto & observation:p.observations) { json resources = json::array(); for (const auto & resource : observation.resource_refs) resources.push_back(serialize_resource_ref(resource)); json datasets = json::array(); for (const auto & dataset : observation.dataset_refs) datasets.push_back({{"uri",dataset.uri},{"name",dataset.name},{"row_count",dataset.row_count},{"column_count",dataset.column_count},{"source_resource_uri",dataset.source_resource_uri},{"source_representation",dataset.source_representation}}); observations.push_back({{"id",observation.id},{"source",observation.source},{"summary",observation.summary},{"confidence",observation.confidence},{"evidence_ids",observation.evidence_ids},{"resource_refs",resources},{"dataset_refs",datasets},{"created_at",observation.created_at}}); } for(const auto & constraint:p.constraints) constraints.push_back({{"id",constraint.id},{"description",constraint.description},{"hard",constraint.hard}}); for(const auto & assumption:p.assumptions) assumptions.push_back({{"id",assumption.id},{"statement",assumption.statement},{"confidence",assumption.confidence},{"valid",assumption.valid},{"evidence_ids",assumption.evidence_ids}}); json out={{"id",p.id},{"namespace_id",p.namespace_id},{"session_id",p.session_id},{"project_id",p.project_id},{"turn_id",p.turn_id},{"source_revision",p.source_revision},{"selection_description",p.selection_description}, {"phase_review_required", p.phase_review_required}, {"supersedes_blueprints", p.supersedes_blueprints},{"kind",kind_name(p.kind)},{"derived_from_plan_id",p.derived_from_plan_id},{"scope",scope_name(p.scope)},{"status",status_name(p.status)},{"purpose",p.purpose},{"goal",p.goal},{"success_criteria",p.success_criteria},{"required_capabilities",p.required_capabilities},{"steps",steps},{"observations",observations},{"constraints",constraints},{"assumptions",assumptions},{"workflow_bindings",bindings},{"active_step_id",p.active_step_id},{"next_action",p.next_action},{"version",p.version},{"created_at",p.created_at},{"updated_at",p.updated_at}}; if(p.workflow_definition)out["workflow_definition"]={{"workflow_ref",p.workflow_definition->workflow_ref},{"workflow_revision",p.workflow_definition->workflow_revision},{"family",p.workflow_definition->family},{"graph_revision",p.workflow_definition->graph_revision},{"allowed_tools",p.workflow_definition->allowed_tools}}; return out; }
static json serialize_with_route_fields(const common_plan_state & p) {
    auto value = serialize(p);
    for (size_t i = 0; i < p.observations.size(); ++i) {
        if (p.observations[i].resource_read_provenance) {
            const auto & provenance = *p.observations[i].resource_read_provenance;
            value["observations"][i]["resource_read_provenance"] = {
                {"task_fingerprint", provenance.task_fingerprint},
                {"intent", provenance.intent},
                {"source_uri", provenance.source_uri},
                {"source_fingerprint", provenance.source_fingerprint},
                {"representation", provenance.representation},
                {"source_parent_uri", provenance.source_parent_uri}};
        }
    }
    for(size_t i=0;i<p.observations.size();++i){
        for(size_t j=0;j<p.observations[i].dataset_refs.size();++j){
            const auto & ref=p.observations[i].dataset_refs[j];
            auto & saved=value["observations"][i]["dataset_refs"][j];
            saved["source_provider"]=ref.source_provider;saved["source_operation"]=ref.source_operation;
            saved["source_request_json"]=ref.source_request_json;saved["retrieved_at"]=ref.retrieved_at;
            saved["content_hash"]=ref.content_hash;
        }
    }
    // Keep the graph contract intact on the Cozo path as well.  The compact
    // legacy serializer above predates capability-first workflow definitions.
    if (p.workflow_definition) value["workflow_definition"] = serialize_workflow_definition(*p.workflow_definition);
    value["workflow_policy"] = workflow_policy_name(p.workflow_policy);
    value["procedure_refs"] = p.procedure_refs;
    if (p.workflow_definition) value["workflow_definition"] = serialize_workflow_definition(*p.workflow_definition);
    if (p.selected_workflow) value["selected_workflow"] = common_plan_workflow_binding_to_json(*p.selected_workflow);
    if (p.route_binding) value["route_binding"] = {
        {"route_id", p.route_binding->route_id},
        {"blueprint_ref", p.route_binding->blueprint_ref},
        {"blueprint_revision", p.route_binding->blueprint_revision},
        {"workflow_ref", p.route_binding->workflow_ref},
        {"workflow_revision", p.route_binding->workflow_revision},
        {"graph_revision", p.route_binding->graph_revision},
        {"execution_envelope_fingerprint", p.route_binding->execution_envelope_fingerprint},
        {"policy_revision", p.route_binding->policy_revision},
        {"continuation_link_id", p.route_binding->continuation_link_id},
        {"continuation_source_fingerprint", p.route_binding->continuation_source_fingerprint},
        {"workflow_step_start_index", p.route_binding->workflow_step_start_index},
    };
    value["workflow_call_stack"] = json::array();
    for (const auto & frame : p.workflow_call_stack)
        value["workflow_call_stack"].push_back(common_plan_workflow_call_to_json(frame, serialize_workflow_definition));
    value["workflow_continuation_history"] = json::array();
    for (const auto & item : p.workflow_continuation_history) value["workflow_continuation_history"].push_back({
        {"link_id", item.link_id}, {"source_fingerprint", item.source_fingerprint},
        {"source_workflow_ref", item.source_workflow_ref},
        {"source_workflow_revision", item.source_workflow_revision},
        {"source_terminal_state", item.source_terminal_state},
        {"target_workflow_ref", item.target_workflow_ref},
        {"target_workflow_revision", item.target_workflow_revision}, {"source_observation_id", item.source_observation_id}});
    return value;
}

static bool deserialize(const std::string & text, common_plan_state & p) {
    auto j = json::parse(text, nullptr, false);
    if (!j.is_object()) return false;

    p = {};
    p.id = j.value("id", std::string{});
    p.namespace_id = j.value("namespace_id", std::string("local"));
    p.session_id = j.value("session_id", std::string{});
    p.project_id = j.value("project_id", std::string{});
    p.turn_id = j.value("turn_id", std::string{});
    p.source_revision = j.value("source_revision", std::string{});
    p.selection_description = j.value("selection_description", std::string{});
    p.phase_review_required = j.value("phase_review_required", false);
    p.supersedes_blueprints = j.value("supersedes_blueprints", std::vector<std::string>{});
    p.kind = parse_kind(j.value("kind", std::string("task")));
    if (j.contains("derived_from_plan_id") && !j["derived_from_plan_id"].is_null()) p.derived_from_plan_id = j["derived_from_plan_id"].get<std::string>();
    p.scope = parse_scope(j.value("scope", std::string("turn")));
    p.status = parse_status(j.value("status", std::string("proposed")));
    p.goal = j.value("goal", std::string{});
    p.purpose = j.value("purpose", p.goal);
    p.success_criteria = j.value("success_criteria", std::string{});
    p.required_capabilities = j.value("required_capabilities", std::vector<std::string>{});
    p.workflow_policy = parse_workflow_policy(j.value("workflow_policy", std::string("preferred")));
    p.procedure_refs = j.value("procedure_refs", std::vector<std::string>{});
    for (const auto & binding : j.value("workflow_bindings", json::array())) p.workflow_bindings.push_back(common_plan_workflow_binding_from_json(binding));
    for (const auto & frame : j.value("workflow_call_stack", json::array()))
        p.workflow_call_stack.push_back(common_plan_workflow_call_from_json(frame, parse_workflow_definition));
    if (j.contains("selected_workflow") && j["selected_workflow"].is_object()) p.selected_workflow = common_plan_workflow_binding_from_json(j["selected_workflow"]);
    if (j.contains("workflow_definition") && j["workflow_definition"].is_object()) p.workflow_definition=parse_workflow_definition(j["workflow_definition"]);
    if (j.contains("route_binding") && j["route_binding"].is_object()) { const auto & binding=j["route_binding"]; p.route_binding=common_plan_route_binding{binding.value("route_id",std::string{}),binding.value("blueprint_ref",std::string{}),binding.value("blueprint_revision",std::string{}),binding.value("workflow_ref",std::string{}),binding.value("workflow_revision",std::string{}),binding.value("graph_revision",std::string{}),binding.value("execution_envelope_fingerprint",std::string{}),binding.value("policy_revision",std::string{}),binding.value("continuation_link_id",std::string{}),binding.value("continuation_source_fingerprint",std::string{}),binding.value("workflow_step_start_index",size_t(0))}; }
    for (const auto & item : j.value("workflow_continuation_history", json::array())) p.workflow_continuation_history.push_back({
        item.value("link_id", std::string{}), item.value("source_fingerprint", std::string{}),
        item.value("source_workflow_ref", std::string{}), item.value("source_workflow_revision", std::string{}),
        item.value("source_terminal_state", std::string{}), item.value("target_workflow_ref", std::string{}),
        item.value("target_workflow_revision", std::string{}), item.value("source_observation_id", std::string{})});
    if (j.contains("active_step_id") && !j["active_step_id"].is_null()) p.active_step_id = j["active_step_id"].get<std::string>();
    if (j.contains("next_action") && !j["next_action"].is_null()) p.next_action = j["next_action"].get<std::string>();
    p.version = j.value("version", uint64_t(0));
    p.created_at = j.value("created_at", int64_t(0));
    p.updated_at = j.value("updated_at", int64_t(0));

    if (j.contains("steps")) {
        for (const auto & s : j["steps"]) {
            common_plan_step x;
            x.id = s.value("id", std::string{});
            x.title = s.value("title", std::string{});
            x.objective = s.value("objective", std::string{});
            x.intended_contribution = s.value("intended_contribution", x.objective);
            x.mode = parse_step_mode(s.value("mode", std::string("final_response")));
            x.status = parse_step_status(s.value("status", std::string("pending")));
            x.depends_on = s.value("depends_on", std::vector<std::string>{});
            x.blocked_by = s.value("blocked_by", std::vector<std::string>{});
            x.required_evidence = s.value("required_evidence", std::vector<std::string>{});
            x.source_memory_ids = s.value("source_memory_ids", std::vector<std::string>{});
            x.optional = s.value("optional", false);
            x.generated_from_memory = s.value("generated_from_memory", false);
            x.created_at = s.value("created_at", int64_t(0));
            x.updated_at = s.value("updated_at", int64_t(0));
            if (s.contains("selected_tool") && s["selected_tool"].is_string()) x.selected_tool = s["selected_tool"].get<std::string>();
            if (s.contains("result_summary") && s["result_summary"].is_string()) x.result_summary = s["result_summary"].get<std::string>();
            if (s.contains("semantic_alias") && s["semantic_alias"].is_string()) x.semantic_alias = s["semantic_alias"].get<std::string>();
            if (s.contains("method_phase_id") && s["method_phase_id"].is_string()) x.method_phase_id = s["method_phase_id"].get<std::string>();
            if (s.contains("method_turn_id") && s["method_turn_id"].is_string()) x.method_turn_id = s["method_turn_id"].get<std::string>();
            if(s.contains("artifact_binding")&&s["artifact_binding"].is_object()){const auto & b=s["artifact_binding"];x.artifact_binding=common_plan_artifact_binding{b.value("transition_id",std::string{}),b.value("profile_ref",std::string{}),b.value("profile_revision",std::string{}),b.value("section_id",std::string{}),b.value("snapshot_id",std::string{})};} else x.artifact_binding=common_plan_artifact_binding_effective(x);
            if (s.contains("tool_call") && s["tool_call"].is_object() && s["tool_call"].value("name", std::string{}).size()) {
                x.tool_call = common_plan_tool_call{
                    s["tool_call"].value("name", std::string{}),
                    s["tool_call"].value("arguments_json", std::string("{}"))
                };
            }
            if (x.tool_call) common_plan_tool_result_requirement_from_json(s["tool_call"], *x.tool_call);
            p.steps.push_back(std::move(x));
        }
    }

    if (j.contains("observations")) {
        for (const auto & observation : j["observations"]) {
            common_plan_observation value;
            value.id = observation.value("id", std::string{});
            value.source = observation.value("source", std::string{});
            value.summary = observation.value("summary", std::string{});
            value.confidence = observation.value("confidence", 0.5f);
            value.evidence_ids = observation.value("evidence_ids", std::vector<std::string>{});
            if (observation.contains("resource_refs") && observation["resource_refs"].is_array()) {
                for (const auto & resource : observation["resource_refs"]) {
                    if (resource.is_object()) value.resource_refs.push_back(parse_resource_ref(resource));
                }
            }
            if (observation.contains("dataset_refs") && observation["dataset_refs"].is_array()) {
                for (const auto & dataset : observation["dataset_refs"]) {
                    if(!dataset.is_object())continue;
                    common_agent_dataset_ref ref;
                    ref.uri=dataset.value("uri",std::string{});ref.name=dataset.value("name",std::string{});
                    ref.row_count=dataset.value("row_count",size_t(0));ref.column_count=dataset.value("column_count",size_t(0));
                    ref.source_resource_uri=dataset.value("source_resource_uri",std::string{});
                    ref.source_representation=dataset.value("source_representation",std::string{});
                    ref.source_provider=dataset.value("source_provider",std::string{});
                    ref.source_operation=dataset.value("source_operation",std::string{});
                    ref.source_request_json=dataset.value("source_request_json",std::string{});
                    ref.retrieved_at=dataset.value("retrieved_at",int64_t(0));ref.content_hash=dataset.value("content_hash",std::string{});
                    value.dataset_refs.push_back(std::move(ref));
                }
            }
            value.created_at = observation.value("created_at", int64_t(0));
            if (observation.contains("resource_read_provenance") && observation["resource_read_provenance"].is_object()) {
                const auto & provenance = observation["resource_read_provenance"];
                value.resource_read_provenance = common_plan_resource_read_provenance{
                    provenance.value("task_fingerprint", std::string{}),
                    provenance.value("intent", std::string{}),
                    provenance.value("source_uri", std::string{}),
                    provenance.value("source_fingerprint", std::string{}),
                    provenance.value("representation", std::string{}),
                    provenance.value("source_parent_uri", std::string{})};
            }
            p.observations.push_back(std::move(value));
        }
    }
    if (j.contains("constraints")) for (const auto & constraint : j["constraints"]) p.constraints.push_back({constraint.value("id", std::string{}), constraint.value("description", std::string{}), constraint.value("hard", true)});
    if (j.contains("assumptions")) for (const auto & assumption : j["assumptions"]) { common_plan_assumption value; value.id = assumption.value("id", std::string{}); value.statement = assumption.value("statement", std::string{}); value.confidence = assumption.value("confidence", 0.5f); value.valid = assumption.value("valid", true); value.evidence_ids = assumption.value("evidence_ids", std::vector<std::string>{}); p.assumptions.push_back(std::move(value)); }

    return !p.id.empty();
}
common_plan_cozo_store::common_plan_cozo_store() = default; common_plan_cozo_store::~common_plan_cozo_store(){close();}
bool common_plan_cozo_store::run(const std::string & script,const std::string & params,std::string & out,std::string & error)const{if(db_id<0){error="Cozo plan store is not open";return false;}char*r=cozo_run_query(db_id,script.c_str(),params.empty()?"{}":params.c_str(),false);if(!r){error="Cozo query failed";return false;}out=r;cozo_free_str(r);auto j=json::parse(out,nullptr,false);if(j.is_object()&&!j.value("ok",true)){error="Cozo query failed: "+j.value("message",std::string("unknown"));return false;}error.clear();return true;}
bool common_plan_cozo_store::reload_cache(std::string & error){ cache.close(); if(!cache.open("",error))return false; std::string out; if(!run("?[id, state_json] := *agent_plan[id, state_json]","{}",out,error))return false; auto plans=json::parse(out,nullptr,false); for(const auto &row:plans["rows"]){common_plan_state p;if(!deserialize(row[1].get<std::string>(),p)||!cache.create(p,error))return false;} if(!run("?[plan_id, sequence, event_json] := *agent_plan_event[plan_id, sequence, event_json]","{}",out,error))return false; std::map<std::string,std::vector<common_plan_event>> events; auto rows=json::parse(out,nullptr,false); for(const auto &row:rows["rows"]){auto value=json::parse(row[2].get<std::string>(),nullptr,false); common_plan_event event; event.sequence=row[1].get<uint64_t>(); if(value.is_object()){event.accepted=value.value("accepted",false);event.prior_version=value.value("prior_version",uint64_t(0));event.new_version=value.value("new_version",uint64_t(0));event.reason_summary=value.value("reason_summary",std::string{});} events[row[0].get<std::string>()].push_back(std::move(event));} for(auto &entry:events)if(!cache.restore_history(entry.first,std::move(entry.second),error))return false; error.clear();return true; }
bool common_plan_cozo_store::open(const std::string & path,std::string & error){close();int32_t id=-1;char*e=cozo_open_db("sqlite",(path.empty()?"plan.cozo":path).c_str(),"{}",&id);if(e){error=e;cozo_free_str(e);return false;}db_id=id;std::string out;if(!run("::relations","{}",out,error)){close();return false;}auto relations=json::parse(out,nullptr,false);bool has_plan=false,has_event=false;for(const auto &row:relations["rows"]){if(row.is_array()&&row[0].is_string()){has_plan|=row[0]=="agent_plan";has_event|=row[0]=="agent_plan_event";}}if(has_plan!=has_event){error="Cozo plan database has an incomplete schema";close();return false;}if(!has_plan&&!run(common_plan_cozo_schema_script(),"{}",out,error)){close();return false;}if(!reload_cache(error)){close();return false;}return true;}
void common_plan_cozo_store::close(){cache.close();if(db_id>=0){cozo_close_db(db_id);db_id=-1;}}
bool common_plan_cozo_store::persist_plan(const common_plan_state&p,std::string&error){std::string out;json rows=json::array({json::array({p.id,serialize_with_route_fields(p).dump()})});return run("?[id, state_json] <- $rows :put agent_plan { id => state_json }",json({{"rows",rows}}).dump(),out,error);}
bool common_plan_cozo_store::create(const common_plan_state&p,std::string&error){if(!persist_plan(p,error))return false;return cache.create(p,error);}
std::optional<common_plan_state> common_plan_cozo_store::get(const std::string&id,std::string&error){return cache.get(id,error);}
std::vector<common_plan_state> common_plan_cozo_store::list(std::string&error){return cache.list(error);}
bool common_plan_cozo_store::apply(const common_plan_operation&o,common_plan_state&updated,std::string&error){auto prior=cache.get(o.plan_id,error);if(!prior)return false;if(!cache.apply(o,updated,error)){const auto original=error;std::string ignored;reload_cache(ignored);error=original;return false;}if(!persist_plan(updated,error)){const auto original=error;std::string ignored;reload_cache(ignored);error=original;return false;}auto events=cache.history(o.plan_id,error);const auto &e=events.back();std::string out;json rows=json::array({json::array({o.plan_id,e.sequence,json({{"accepted",e.accepted},{"prior_version",e.prior_version},{"new_version",e.new_version},{"operation",common_plan_operation_kind_name(o.kind)},{"reason_summary",e.reason_summary},{"evidence_ids",o.evidence_ids}}).dump()})});if(run("?[plan_id, sequence, event_json] <- $rows :put agent_plan_event { plan_id, sequence => event_json }",json({{"rows",rows}}).dump(),out,error))return true;const auto original=error;std::string rollback_error;persist_plan(*prior,rollback_error);std::string ignored;reload_cache(ignored);error=original;return false;}
std::vector<common_plan_event> common_plan_cozo_store::history(const std::string&id,std::string&error){return cache.history(id,error);}
bool common_plan_cozo_store::erase(const std::string&id,std::string&error){std::string out;if(!run("?[id] <- [[$id]] :delete agent_plan { id }",json({{"id",id}}).dump(),out,error))return false;if(!run("?[plan_id, sequence] := *agent_plan_event[plan_id, sequence, event_json], plan_id == $id :delete agent_plan_event { plan_id, sequence }",json({{"id",id}}).dump(),out,error))return false;return cache.erase(id,error);}
