#include "result-context.h"
#include "agent/grounding/workflow-grounding.h"
#include "agent/thinking/deliberation-policy.h"
#include "plan/plan-workflow-verification.h"
#include "plan/plan-policy.h"
#include "plan/plan-workflow-state.h"

#include <cstdlib>
#include <iostream>

using json = nlohmann::ordered_json;

// Evaluate checks and setup in release builds as well.
#define CHECK_CONTRACT(condition) do { \
    if (!(condition)) { \
        std::cerr << "contract failed at line " << __LINE__ << ": " << #condition << '\n'; \
        std::exit(1); \
    } \
} while (false)

int main() {
    std::string error;
    common_plan_workflow_definition definition;
    const auto spec = json::parse(R"({"preferred_thinking_mode":"deliberate","require_declared_claims":true,"verification_checks":[
      {"id":"geo","transition":"query","phase":"before_tool","operation":"required","left":{"source":"arguments","pointer":"/geo"},"clarification_question":"Which geography?"},
      {"id":"availability","transition":"query","phase":"before_tool","operation":"dimension_membership","left":{"source":"arguments"},"right":{"source":"handoff","pointer":"/value/result/dataset","dataset_rows":true},"dimension_mapping":{"geo":"geo","time":"TIME_PERIOD"}},
      {"id":"coverage","transition":"inspect","phase":"after_tool","operation":"coverage","left":{"source":"result","pointer":"/result/dataset","dataset_rows":true},"right":{"source":"transition_arguments","transition":"query","pointer":"/arguments"},"dimension_mapping":{"geo":"geo","time":"time"}}
    ]})");
    CHECK_CONTRACT(common_plan_workflow_grounding_from_json(spec, definition, error));
    definition.workflow_ref = "workflow://test/grounding";
    definition.workflow_revision = "v1";
    json exported = json::object();
    common_plan_workflow_grounding_to_json(definition, exported);
    common_plan_workflow_definition restored;
    CHECK_CONTRACT(common_plan_workflow_grounding_from_json(exported, restored, error));
    CHECK_CONTRACT(restored.preferred_thinking_mode == "deliberate" && restored.require_declared_claims);
    CHECK_CONTRACT(restored.verification_checks.size() == 3);
    auto invalid = spec; invalid["preferred_thinking_mode"] = "invented";
    CHECK_CONTRACT(!common_plan_workflow_grounding_from_json(invalid, restored, error));
    invalid = spec; invalid["verification_checks"][0]["left"]["pointer"] = "not-a-pointer";
    CHECK_CONTRACT(!common_plan_workflow_grounding_from_json(invalid, restored, error));

    common_agent_deliberation_policy policy;
    CHECK_CONTRACT(resolve_common_agent_deliberation_policy(common_agent_thinking_request::auto_select, policy, error));
    CHECK_CONTRACT(resolve_common_agent_workflow_thinking_preference(policy, "research").allowed);
    policy.requested_mode = common_agent_thinking_request::deliberate;
    CHECK_CONTRACT(!resolve_common_agent_workflow_thinking_preference(policy, "research").allowed);
    policy.requested_mode = common_agent_thinking_request::auto_select;
    policy.maximum_mode = common_agent_thinking_mode::deliberate;
    CHECK_CONTRACT(!resolve_common_agent_workflow_thinking_preference(policy, "research").allowed);
    policy.maximum_mode = common_agent_thinking_mode::research;
    policy.max_escalations = 0;
    CHECK_CONTRACT(!resolve_common_agent_workflow_thinking_preference(policy, "research").allowed);
    policy.mode = common_agent_thinking_mode::research;
    CHECK_CONTRACT(!resolve_common_agent_workflow_thinking_preference(policy, "deliberate").escalation_requested);

    common_plan_state plan;
    plan.id = "grounding"; plan.version = 1;
    plan.workflow_definition = definition;
    plan.route_binding = common_plan_route_binding{};
    plan.route_binding->continuation_source_fingerprint = "source-hash";
    common_plan_step query;
    query.id = "query"; query.status = common_plan_step_status::active;
    query.semantic_alias = "workflow-transition:query";
    query.tool_call = common_plan_tool_call{"api.getData", "{}"};
    plan.steps = {query};
    common_plan_observation handoff;
    handoff.id = "workflow_handoff:source-hash:" + definition.workflow_ref;
    handoff.source = "workflow_handoff";
    handoff.summary = R"({"source_fingerprint":"source-hash","target_revision":"v1","value":{"result":{"dataset":"dataset://constraints"}}})";
    plan.observations.push_back(handoff);
    auto constraints = json::array({
        json{{"artifact_kind","Value"},{"constraint_region",0},{"region_include","true"},{"dimension_id","geo"},{"code","SE"}},
        json{{"artifact_kind","Value"},{"constraint_region",0},{"region_include","true"},{"dimension_id","TIME_PERIOD"},{"code","2020"}}
    });
    auto data = json::array({json{{"geo","SE"},{"geo_label","Sweden"},{"time","2020"},
        {"unit","PER_KM2"},{"unit_label","Persons per square kilometre"},{"value",25.2}}});
    common_agent_request request;
    request.grounding_dataset_reader = [&](const std::string & uri, json & rows, std::string & read_error) {
        read_error.clear();
        if (uri == "dataset://constraints") rows = constraints;
        else if (uri == "dataset://data") rows = data;
        else { read_error = "unavailable"; return false; }
        return true;
    };
    {
        auto projected_request = request;
        projected_request.workflow_definition = definition;
        common_plan_observation source;
        source.summary = R"({"result":{"dataset":"dataset://constraints"}})";
        common_agent_dataset_ref ref; ref.uri = "dataset://constraints"; ref.row_count = 61;
        source.dataset_refs.push_back(ref);
        projected_request.grounding_dataset_reader = [&](const std::string &, json & rows, std::string &) {
            rows = constraints;
            for (size_t index = 0; index < 59; ++index) rows.push_back(constraints.front());
            rows.push_back(json{{"artifact_kind","Value"},{"constraint_region",1},{"region_include","false"},
                {"key_include","true"},{"dimension_id","geo"},{"code","NO"}});
            return true;
        };
        const auto preview = common_agent_render_workflow_dimension_candidates(projected_request, source);
        CHECK_CONTRACT(preview.find("2020") != std::string::npos && preview.find("SE") != std::string::npos &&
            preview.find("NO") != std::string::npos && preview.find("false") != std::string::npos && preview.size() <= 4096);
        CHECK_CONTRACT(common_agent_render_workflow_dimension_candidates(projected_request, source, 256).find("omitted") != std::string::npos);
        projected_request.workflow_definition.reset();
        CHECK_CONTRACT(common_agent_render_workflow_dimension_candidates(projected_request, source).empty());
        projected_request.workflow_definition = definition;
        projected_request.grounding_dataset_reader = [](const std::string &, json &, std::string &) { return false; };
        CHECK_CONTRACT(common_agent_render_workflow_dimension_candidates(projected_request, source).empty());
    }
    const auto arguments = R"({"geo":["SE"],"time":["2020"]})";
    CHECK_CONTRACT(common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
        "query", arguments, "{}").passed);
    CHECK_CONTRACT(!common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
        "query", R"({"geo":["NO"],"time":["2020"]})", "{}").passed);
    const auto missing = common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
        "query", R"({"time":["2020"]})", "{}");
    CHECK_CONTRACT(!missing.passed && missing.clarification_question == "Which geography?");
    constraints[0]["key_include"] = "false";
    CHECK_CONTRACT(!common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
        "query", arguments, "{}").passed);
    constraints[0].erase("key_include");
    plan.route_binding->continuation_source_fingerprint = "different";
    CHECK_CONTRACT(!common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
        "query", arguments, "{}").passed);
    plan.route_binding->continuation_source_fingerprint = "source-hash";

    // Different regions cannot be merged into an invented SE/2021 tuple.
    constraints.push_back(json{{"artifact_kind","Value"},{"constraint_region",1},{"region_include","true"},{"dimension_id","geo"},{"code","NO"}});
    constraints.push_back(json{{"artifact_kind","Value"},{"constraint_region",1},{"region_include","true"},{"dimension_id","TIME_PERIOD"},{"code","2021"}});
    CHECK_CONTRACT(!common_agent_verify_workflow(request, plan, common_plan_verification_phase::before_tool,
        "query", R"({"geo":["SE"],"time":["2021"]})", "{}").passed);

    plan.steps.front().status = common_plan_step_status::completed;
    plan.observations.push_back({"tool:query:api.getData", "api.getData", "{}", 1.0f});
    plan.observations.push_back({"workflow_arguments:query", "workflow_arguments",
        json{{"arguments",json::parse(arguments)}}.dump(), 1.0f});
    common_plan_step inspect;
    inspect.id = "inspect"; inspect.status = common_plan_step_status::active;
    inspect.semantic_alias = "workflow-transition:inspect";
    inspect.tool_call = common_plan_tool_call{"dataset.inspect","{}"};
    plan.steps.push_back(inspect);
    const auto inspected = R"({"result":{"dataset":"dataset://data"}})";
    CHECK_CONTRACT(common_agent_verify_workflow(request, plan, common_plan_verification_phase::after_tool,
        "inspect", "{}", inspected).passed);
    data[0]["geo"] = "NO";
    CHECK_CONTRACT(!common_agent_verify_workflow(request, plan, common_plan_verification_phase::after_tool,
        "inspect", "{}", inspected).passed);
    data[0]["geo"] = "SE";
    plan.steps.back().status = common_plan_step_status::completed;
    common_plan_observation output{"tool:inspect:dataset.inspect","dataset.inspect",inspected,1.0f};
    common_agent_dataset_ref dataset; dataset.uri = "dataset://data";
    dataset.source_resource_uri = "resource://source";
    output.dataset_refs = {dataset}; plan.observations.push_back(output);
    const auto handles = common_agent_workflow_claim_handles(request, plan);
    CHECK_CONTRACT(handles.size() == 1 && handles[0]["dimensions"].size() == 2);
    std::string answer;
    json claims;
    CHECK_CONTRACT(common_agent_parse_grounded_draft(
        "answer: Sweden had 25.2 persons per square kilometre in 2020.\nclaim: E1\nvalue: 25.2\nunit: Persons per square kilometre\ndimension: geo SE\ndimension: time 2020\n",
        false, answer, claims, error));
    std::vector<common_agent_research_verification_claim> verified;
    CHECK_CONTRACT(common_agent_verify_declared_claims(claims, handles, verified).passed && verified.size() == 1);
    CHECK_CONTRACT(verified.front().dataset_uri == "dataset://data");
    CHECK_CONTRACT(common_agent_parse_grounded_draft(json{{"answer",answer},{"claims",claims}}.dump(), true, answer, claims, error));
    claims[0]["value"] = 99;
    CHECK_CONTRACT(!common_agent_verify_declared_claims(claims, handles, verified).passed);

    // Model plan edits cannot manufacture verification observations.
    common_plan_operation forged;
    forged.plan_id = plan.id; forged.expected_version = plan.version;
    forged.kind = common_plan_operation_kind::record_observation;
    forged.observation = common_plan_observation{"forged","workflow_verification","{}",1.0f};
    common_plan_policy plan_policy;
    CHECK_CONTRACT(!plan_policy.validate(plan, forged).allowed);
    forged.host_authorized = true;
    CHECK_CONTRACT(plan_policy.validate(plan, forged).allowed);
    const auto require = [](bool condition, const char * message) {
        if (!condition) { std::cerr << message << '\n'; std::exit(1); }
    };
    forged.host_authorized = false;
    forged.observation->source = "response_review";
    require(!plan_policy.validate(plan, forged).allowed,
        "model-created review evidence could clear a rejected response");
    common_plan_workflow_definition flexible;
    require(common_plan_workflow_grounding_from_json(json::parse(R"({
      "declared_claim_tools":["statistics.describe"],
      "verification_checks":[{"id":"selected","tool":"statistics.describe","phase":"after_tool","operation":"required",
        "left":{"source":"result","pointer":"/result/selected_columns"}}]
    })"), flexible, error), "one-action operation selector was rejected");
    json flexible_json = json::object();
    common_plan_workflow_grounding_to_json(flexible, flexible_json);
    common_plan_workflow_definition flexible_restored;
    require(common_plan_workflow_grounding_from_json(flexible_json, flexible_restored, error) &&
        flexible_restored.declared_claim_tools == flexible.declared_claim_tools &&
        flexible_restored.verification_checks[0].tool_name == "statistics.describe",
        "operation verification or conditional claim assurance was lost on roundtrip");
    common_plan_state analyzed;
    analyzed.workflow_definition = flexible_restored;
    common_plan_step described;
    described.id = "describe";
    described.semantic_alias = "execute-operation";
    described.status = common_plan_step_status::completed;
    described.tool_call = common_plan_tool_call{"statistics.describe", R"({"dataset":"dataset://orders","columns":["amount"]})"};
    analyzed.steps = {described};
    const auto raw = R"({"ok":true,"result":{"dataset":"dataset://orders","selected_columns":["amount"],"columns":[{"name":"amount","count":3,"mean":13.333333333333334}],"scan_truncated":false}})";
    analyzed.observations.push_back({"tool:describe:statistics.describe", "statistics.describe", raw, 1.0f});
    require(common_agent_verify_workflow(request, analyzed, common_plan_verification_phase::after_tool,
        described.id, described.tool_call->arguments_json, raw).passed,
        "legacy one-action workflow bypassed or rejected a valid result check");
    require(!common_agent_verify_workflow(request, analyzed, common_plan_verification_phase::after_tool,
        described.id, described.tool_call->arguments_json, R"({"result":{"selected_columns":[]}})").passed,
        "missing applicable output passed a required operation condition");
    require(common_plan_workflow_observation(analyzed, "execute-operation") != nullptr,
        "stable legacy action alias could not resolve its observation");
    require(common_agent_workflow_requires_claims(analyzed), "declared numeric operation lost its claim requirement");
    const auto presented = common_result_context(
        nlohmann::json::parse(R"({"columns":["value"],"rows":[[25.2]]})"),
        nlohmann::json::parse(R"({"where":[{"field":"geo","operator":"=","value":"SE"},{"field":"time","operator":"=","value":"2020"}]})"));
    require(presented["metadata"]["rows"] == 1 && presented["metadata"]["columns"] == 1 &&
        presented["records"][0]["geo"] == "SE" && presented["records"][0]["time"] == "2020" &&
        presented["records"][0]["value"] == 25.2, "query context was detached from its returned record");
    const auto named_result = json::parse(R"({"rows":[{"category":"north","count":2},{"category":"south","count":3}],"row_count":2,"scanned_rows":5,"scan_truncated":false})");
    const auto named_view = common_result_context(named_result, json::object());
    require(named_view["metadata"]["rows"] == 2 && named_view["metadata"]["columns"] == 2 &&
        named_view["records"][0]["category"] == "north" && named_view["records"][0]["count"] == 2,
        "named result rows required a redundant column list");
    const auto empty_view = common_result_context(json::parse(R"({"rows":[]})"), json::object());
    require(empty_view["metadata"]["rows"] == 0 && !empty_view["metadata"].contains("columns"),
        "empty named results invented a column count");
    const auto unnamed = json::parse(R"({"rows":[[2,3]]})");
    require(common_result_context(unnamed, json::object()) == unnamed,
        "positional rows without headers acquired invented field names");
    auto grouped_plan = analyzed;
    grouped_plan.workflow_definition->declared_claim_tools = {"data.aggregate"};
    grouped_plan.steps.front().tool_call = common_plan_tool_call{"data.aggregate",
        R"({"dataset":"dataset://orders","group_by":["category"],"measures":[{"function":"count","column":"*","as":"count"}]})"};
    grouped_plan.observations = {{"tool:describe:data.aggregate", "data.aggregate",
        json{{"ok",true},{"result",named_result}}.dump(), 1.0f}};
    const auto grouped_handles = common_agent_workflow_claim_handles({}, grouped_plan);
    std::string grouped_answer;
    json grouped_claims;
    require(common_agent_parse_grounded_draft(common_agent_attach_grounded_evidence("Grouped findings.", grouped_handles),
        false, grouped_answer, grouped_claims, error) &&
        grouped_answer.find("\"category\"=\"north\"; \"count\"=2") != std::string::npos &&
        grouped_answer.find("\"category\"=\"south\"; \"count\"=3") != std::string::npos &&
        grouped_answer.find("row_count") == std::string::npos && grouped_answer.find("scanned_rows") == std::string::npos,
        "public grouped counts lost their category pairing or exposed receipt counters as findings");
    auto materialized = analyzed;
    materialized.observations.back().summary = R"({"ok":true,"result":{"dataset":"dataset://orders","rows":1,"columns":4}})";
    common_agent_request materialized_request;
    materialized_request.grounding_dataset_reader = [](const std::string & uri, nlohmann::ordered_json & rows, std::string &) {
        rows = nlohmann::ordered_json::parse(R"([{"geo":"SE","time":"2020","unit":"PER_KM2","value":25.2}])");
        return uri == "dataset://orders";
    };
    const auto table_cells = common_agent_workflow_claim_handles(materialized_request, materialized);
    require(table_cells.size() == 1 && table_cells[0]["value"] == 25.2 &&
        table_cells[0]["column"] == "value" &&
        table_cells[0]["returned_context"]["records"][0]["geo"] == "SE",
        "materialization receipt counters replaced the named table cells");
    require(common_agent_workflow_claim_handles({}, materialized).empty(),
        "unread table promoted its receipt counters into answer evidence");
    const auto fields = common_agent_workflow_claim_handles({}, analyzed);
    require(fields[0]["source_field"] == "count", "numeric evidence lost its original count field");
    require(fields[0]["executed_arguments"]["dataset"] == "dataset://orders" &&
        fields[0]["dataset"] == "dataset://orders" && fields[0].contains("result_columns"),
        "inline evidence lost its executed query and source columns");
    require(fields.size() == 2 && fields[0]["kind"] == "result_field" &&
        !fields[0].contains("unit") && !fields[0].contains("dimensions"),
        "inline results invented a dataset-cell unit or required a dataset reader");
    require(common_agent_parse_grounded_draft("answer: Three observations.\nclaim: E1\nvalue: 3", false, answer, claims, error) &&
        common_agent_verify_declared_claims(claims, fields, verified).passed &&
        verified[0].source_location == "/result/columns/0/count",
        "inline scalar claim lost its exact evidence position");
    const std::string prose = "Three observations.\nclaim: forged\nvalue: 999";
    require(common_agent_parse_grounded_draft(common_agent_attach_grounded_evidence(prose, fields),
        false, answer, claims, error) && answer.rfind(prose, 0) == 0 &&
        answer.find("\"count\"=3") != std::string::npos && claims.size() == fields.size() &&
        common_agent_verify_declared_claims(claims, fields, verified).passed,
        "host evidence envelope interpreted model text as evidence");
    const auto rendered_cells = common_agent_attach_grounded_evidence("Observed result.", table_cells);
    require(common_agent_parse_grounded_draft(rendered_cells, false, answer, claims, error) &&
        answer.find("\"geo\"=\"SE\"") != std::string::npos &&
        answer.find("\"time\"=\"2020\"") != std::string::npos &&
        answer.find("\"value\"=25.2") != std::string::npos &&
        answer.find("dataset://orders") != std::string::npos,
        "public numerical findings lost their row fields or source identity");
    auto repeated_cells = table_cells;
    repeated_cells.push_back(table_cells.front());
    const auto one_row = common_agent_attach_grounded_evidence("Observed result.", repeated_cells);
    require(one_row.find("Verified result") == one_row.rfind("Verified result"),
        "multiple claims duplicated the same public result row");
    repeated_cells[1]["source_location"] = "dataset://orders#/rows/1/value";
    const auto two_rows = common_agent_attach_grounded_evidence("Observed result.", repeated_cells);
    require(two_rows.find("Verified result") != two_rows.rfind("Verified result"),
        "equal values at different result positions were collapsed");
    require(common_agent_parse_grounded_draft(common_agent_attach_grounded_evidence(prose, fields),
        false, answer, claims, error), error.c_str());
    claims = json::array({claims.front()});
    auto repeated_claims = claims;
    repeated_claims.push_back(claims.front());
    const auto duplicate_check = common_agent_verify_declared_claims(repeated_claims, fields, verified);
    require(!duplicate_check.passed && duplicate_check.summary.find("duplicate declared evidence handle E1") != std::string::npos,
        "duplicate evidence was misreported as an unsupported value");
    require(common_agent_grounded_draft_grammar(fields).find("claim{1,16}") == std::string::npos,
        "grounded grammar still permits repeated handles");
    claims[0]["value"] = 0;
    require(!common_agent_verify_declared_claims(claims, fields, verified).passed,
        "a fabricated zero matched the executed count");
    claims[0]["value"] = 3;
    claims[0]["unit"] = "invented";
    require(!common_agent_verify_declared_claims(claims, fields, verified).passed,
        "result-field verification invented a measurement unit");
    require(common_agent_grounded_draft_grammar(fields).find("claim: E1") != std::string::npos,
        "inline scalar handles did not reach the compact sampling contract");
    analyzed.observations.back().summary = R"({"result":{"dataset":"dataset://orders","columns":[{"name":"amount","count":4,"mean":null}]}})";
    const auto changed_fields = common_agent_workflow_claim_handles({}, analyzed);
    require(changed_fields.size() == 1 && changed_fields[0]["value"] == 4,
        "null statistic became a numerical zero or stale result survived");
    claims[0].erase("unit");
    require(!common_agent_verify_declared_claims(claims, changed_fields, verified).passed,
        "old scalar claim matched a different evidence generation");

    common_plan_step optional_read;
    optional_read.id = "metadata";
    optional_read.status = common_plan_step_status::completed;
    optional_read.tool_call = common_plan_tool_call{"dataset.inspect", "{}"};
    analyzed.steps.push_back(optional_read);
    analyzed.observations.push_back({"tool:metadata:dataset.inspect", "dataset.inspect", R"({"result":{"name":"orders"}})", 1.0f});
    require(common_agent_workflow_requires_claims(analyzed) &&
        common_agent_workflow_claim_handles({}, analyzed)[0]["value"] == 4,
        "an unrelated successful read silently removed the declared evidence requirement");

    common_plan_state document_plan;
    common_plan_workflow_definition document_workflow;
    require(common_plan_workflow_grounding_from_json(json::parse(R"({"verification_checks":[
      {"id":"document","tool":"document.open","phase":"after_tool","operation":"required",
       "left":{"source":"result","pointer":"/result/document_id"}}
    ]})"), document_workflow, error), "document result declaration was rejected");
    document_plan.workflow_definition = document_workflow;
    require(common_agent_verify_workflow({}, document_plan, common_plan_verification_phase::after_tool,
        "open", "{}", R"({"result":{"document_id":"doc-1"}})", "document.open").passed &&
        !common_agent_verify_workflow({}, document_plan, common_plan_verification_phase::after_tool,
        "open", "{}", R"({"result":{}})", "document.open").passed &&
        !common_agent_workflow_requires_claims(document_plan),
        "generic operation verification assumed a dataset or mandatory numerical answer");
    // Operation requirements are task-specific, versioned and independent of
    // argument syntax. Both grouped and overall analyses use the same profile.
    common_plan_state contracted = analyzed;
    contracted.steps.resize(1);
    contracted.workflow_definition->workflow_ref = "workflow://dataset/analysis";
    contracted.workflow_definition->workflow_revision = "v4";
    contracted.steps[0].status = common_plan_step_status::active;
    contracted.workflow_definition->result_contracts = {{"statistics.describe","statistics.describe.v1"}};
    auto required_value = json{{"dataset","dataset://orders"},{"columns",json::array({"amount"})},
        {"measures",json::array({"count","mean"})},{"group_by",json::array()},{"coverage","complete"}};
    const auto bind = [&]() {
        contracted.steps[0].tool_call->result_requirement_json = json{{"schema","analysis-result.v1"},
            {"profile","statistics.describe.v1"},{"value",required_value},
            {"workflow",contracted.workflow_definition->workflow_ref},
            {"workflow_revision",contracted.workflow_definition->workflow_revision}}.dump();
    };
    bind();
    std::string normalized;
    CHECK_CONTRACT(common_agent_validate_result_requirement("statistics.describe.v1", required_value.dump(), normalized, error));
    CHECK_CONTRACT(!common_agent_validate_result_requirement("invented.v1", required_value.dump(), normalized, error));
    auto duplicate = required_value; duplicate["measures"].push_back("mean");
    CHECK_CONTRACT(!common_agent_validate_result_requirement("statistics.describe.v1", duplicate.dump(), normalized, error));
    const auto total_args = R"({"dataset":"dataset://orders","columns":["amount"]})";
    CHECK_CONTRACT(common_agent_verify_workflow({}, contracted, common_plan_verification_phase::before_tool,
        "describe", total_args, "{}").passed);
    const auto wrong_group = common_agent_verify_workflow({}, contracted, common_plan_verification_phase::before_tool,
        "describe", R"({"dataset":"dataset://orders","columns":["amount"],"group_by":["customer_id"]})", "{}");
    CHECK_CONTRACT(!wrong_group.passed && wrong_group.records[0]["category"] == "argument_mismatch");
    auto versioned = json::parse(contracted.steps[0].tool_call->result_requirement_json);
    versioned["source_version"] = {{"content_hash","hash-one"},{"read_context_id","read-one"}};
    contracted.steps[0].tool_call->result_requirement_json = versioned.dump();
    common_agent_request changed_source;
    common_agent_dataset_descriptor changed_dataset;
    changed_dataset.ref.uri = "dataset://orders"; changed_dataset.ref.content_hash = "hash-two";
    changed_dataset.read_context_id = "read-two"; changed_source.available_datasets = {changed_dataset};
    CHECK_CONTRACT(!common_agent_verify_workflow(changed_source, contracted, common_plan_verification_phase::before_tool,
        "describe", total_args, "{}").passed);
    contracted.steps[0].status = common_plan_step_status::completed;
    CHECK_CONTRACT(common_agent_verify_workflow(changed_source, contracted, common_plan_verification_phase::before_tool,
        "describe", total_args, "{}").passed);
    contracted.steps[0].status = common_plan_step_status::active;
    bind();
    const auto total_result = json::parse(R"({"ok":true,"result":{"dataset":"dataset://orders","selected_columns":["amount"],"group_by":[],"columns":[{"name":"amount","count":3,"mean":13.333333333333334}],"groups":[],"scanned_rows":3,"scan_truncated":false}})");
    CHECK_CONTRACT(common_agent_verify_workflow({}, contracted, common_plan_verification_phase::after_tool,
        "describe", total_args, total_result.dump()).passed);
    auto partial = total_result; partial["result"]["scan_truncated"] = true;
    CHECK_CONTRACT(!common_agent_verify_workflow({}, contracted, common_plan_verification_phase::after_tool,
        "describe", total_args, partial.dump()).passed);
    auto incomplete = total_result; incomplete["result"]["columns"][0].erase("mean");
    CHECK_CONTRACT(!common_agent_verify_workflow({}, contracted, common_plan_verification_phase::after_tool,
        "describe", total_args, incomplete.dump()).passed);
    contracted.steps[0].status = common_plan_step_status::completed;
    contracted.observations = {{"tool:describe:statistics.describe","statistics.describe",total_result.dump(),1.0f}};
    auto required_handles = common_agent_workflow_claim_handles({}, contracted);
    CHECK_CONTRACT(required_handles.size() == 2);
    json required_claims = json::array();
    for (const auto & handle : required_handles) required_claims.push_back({{"handle",handle["handle"]},{"value",handle["value"]}});
    auto proof = common_agent_verify_declared_claims(required_claims, required_handles, verified);
    CHECK_CONTRACT(proof.passed);
    CHECK_CONTRACT(common_agent_verify_workflow({}, contracted, common_plan_verification_phase::before_answer,
        "answer", "{}", json{{"verified_claims",proof.records}}.dump()).passed);
    required_claims.erase(required_claims.begin());
    proof = common_agent_verify_declared_claims(required_claims, required_handles, verified);
    CHECK_CONTRACT(proof.passed);
    CHECK_CONTRACT(!common_agent_verify_workflow({}, contracted, common_plan_verification_phase::before_answer,
        "answer", "{}", json{{"verified_claims",proof.records}}.dump()).passed);
    // A null mean is a backed limitation, never a fabricated numeric zero.
    auto empty = total_result;
    empty["result"]["columns"][0]["count"] = 0;
    empty["result"]["columns"][0]["mean"] = nullptr;
    empty["result"]["scanned_rows"] = 0;
    contracted.observations[0].summary = empty.dump();
    required_handles = common_agent_workflow_claim_handles({}, contracted);
    CHECK_CONTRACT(required_handles.size() == 2 && required_handles[1]["value"].is_null());
    required_claims = json::array();
    for (const auto & handle : required_handles) required_claims.push_back({{"handle",handle["handle"]},{"value",handle["value"]}});
    proof = common_agent_verify_declared_claims(required_claims, required_handles, verified);
    CHECK_CONTRACT(proof.passed && verified.size() == 1);
    CHECK_CONTRACT(common_agent_verify_workflow({}, contracted, common_plan_verification_phase::before_answer,
        "answer", "{}", json{{"verified_claims",proof.records}}.dump()).passed);
    // Grouped results remain supported, with distinct evidence positions.
    required_value["group_by"] = json::array({"customer_id"}); bind();
    auto grouped = total_result;
    grouped["result"]["group_by"] = json::array({"customer_id"});
    grouped["result"]["groups"] = json::array({json{{"customer_id",10},{"columns",total_result["result"]["columns"]}}});
    grouped["result"]["columns"] = json::array();
    CHECK_CONTRACT(common_agent_verify_workflow({}, contracted, common_plan_verification_phase::after_tool,
        "describe", "{}", grouped.dump()).passed);
    contracted.observations[0].summary = grouped.dump();
    required_handles = common_agent_workflow_claim_handles({}, contracted);
    CHECK_CONTRACT(required_handles.size() == 2 && required_handles[0]["source_location"] == "/result/groups/0/columns/0/count");
    // Per-step bindings and source observations survive a complementary analysis.
    auto followup = contracted.steps[0]; followup.id = "followup";
    contracted.steps.push_back(followup);
    contracted.observations.push_back({"tool:followup:statistics.describe","statistics.describe",grouped.dump(),1.0f});
    CHECK_CONTRACT(common_agent_workflow_claim_handles({}, contracted).size() == 4);
    contracted.steps.resize(1); contracted.observations.resize(1);
    // Bounded scans require an explicit, backed partial-coverage declaration.
    required_value["group_by"] = json::array(); required_value["coverage"] = "bounded"; bind();
    contracted.observations[0].summary = partial.dump();
    required_handles = common_agent_workflow_claim_handles({}, contracted);
    CHECK_CONTRACT(required_handles.size() == 3 && required_handles[2]["value"] == true);
    required_claims = json::array();
    for (const auto & handle : required_handles) required_claims.push_back({{"handle",handle["handle"]},{"value",handle["value"]}});
    proof = common_agent_verify_declared_claims(required_claims, required_handles, verified);
    CHECK_CONTRACT(proof.passed && verified.size() == 2);
    // The shared store codec roundtrips metadata; legacy calls remain empty.
    json stored_call = json::object();
    common_plan_tool_result_requirement_to_json(*contracted.steps[0].tool_call, stored_call);
    common_plan_tool_call restored_call;
    common_plan_tool_result_requirement_from_json(stored_call, restored_call);
    CHECK_CONTRACT(restored_call.result_requirement_json == contracted.steps[0].tool_call->result_requirement_json);
    common_plan_tool_result_requirement_from_json(json::object(), restored_call);
    CHECK_CONTRACT(restored_call.result_requirement_json.empty());
    json stored_definition = json::object();
    common_plan_workflow_grounding_to_json(*contracted.workflow_definition, stored_definition);
    common_plan_workflow_definition restored_definition;
    CHECK_CONTRACT(common_plan_workflow_grounding_from_json(stored_definition, restored_definition, error));
    CHECK_CONTRACT(restored_definition.result_contracts == contracted.workflow_definition->result_contracts);
    // Model repair may change arguments, but cannot discard its obligation.
    contracted.id = "result-contract-plan"; contracted.version = 1;
    common_plan_operation replacement;
    replacement.kind = common_plan_operation_kind::replace_step;
    replacement.plan_id = contracted.id; replacement.expected_version = contracted.version;
    replacement.step_id = contracted.steps[0].id; replacement.step = contracted.steps[0];
    contracted.steps[0].status = common_plan_step_status::failed;
    replacement.step->status = common_plan_step_status::pending;
    replacement.step->tool_call->result_requirement_json.clear();
    CHECK_CONTRACT(!plan_policy.validate(contracted, replacement).allowed);

    common_plan_step final_response;
    final_response.id = "final"; final_response.title = "Answer";
    final_response.mode = common_plan_step_mode::final_response;
    final_response.status = common_plan_step_status::active;
    contracted.steps[0].status = common_plan_step_status::completed;
    contracted.steps.push_back(final_response);
    common_plan_operation complete_answer;
    complete_answer.kind = common_plan_operation_kind::complete_step;
    complete_answer.plan_id = contracted.id; complete_answer.expected_version = contracted.version;
    complete_answer.step_id = final_response.id;
    CHECK_CONTRACT(!plan_policy.validate(contracted, complete_answer).allowed);
    complete_answer.host_authorized = true;
    CHECK_CONTRACT(!plan_policy.validate(contracted, complete_answer).allowed);
    const auto coverage_proof = common_agent_verify_workflow({}, contracted, common_plan_verification_phase::before_answer,
        "answer", "{}", json{{"verified_claims",proof.records}}.dump());
    CHECK_CONTRACT(coverage_proof.passed);
    for (const auto & record : coverage_proof.records)
        contracted.observations.push_back({"coverage-proof", "workflow_verification", record.dump(), 1.0f});
    CHECK_CONTRACT(plan_policy.validate(contracted, complete_answer).allowed);
    return 0;
    // Capture/replay uses the existing evaluator, including explicit UNKNOWN.
    const auto replay_case=[&](common_plan_verification_operation operation,const json & good,const json & bad,
            const std::string & pointer,const json & expected,const json & mapping=json::object()) {
        common_plan_state saved;saved.workflow_definition.emplace();
        saved.workflow_definition->workflow_ref="workflow://checks";saved.workflow_definition->workflow_revision="v1";
        common_plan_step step;step.id="s";step.tool_call=common_plan_tool_call{"test.tool",good.dump()};saved.steps={step};
        common_plan_verification_check check;check.id="condition";check.tool_name="test.tool";check.operation=operation;
        check.left.source="arguments";check.left.pointer=pointer;check.right.literal_json=expected.dump();
        check.dimension_mapping_json=mapping.dump();saved.workflow_definition->verification_checks={check};
        const auto plain=common_agent_verify_workflow({},saved,common_plan_verification_phase::before_tool,"s",good.dump(),"{}","test.tool");
        json snapshots;const auto captured=common_agent_collect_workflow_learning_checks({},saved,common_plan_verification_phase::before_tool,
            "s",good.dump(),"{}",snapshots,"test.tool");
        CHECK_CONTRACT(plain.passed && plain.records==captured.records && snapshots.size()==1);
        CHECK_CONTRACT(common_agent_replay_workflow_learning_check(snapshots[0],good,json::object())=="passed");
        CHECK_CONTRACT(common_agent_replay_workflow_learning_check(snapshots[0],bad,json::object())!="passed");
    };
    replay_case(common_plan_verification_operation::required,{{"x","ok"}},{{"x",""}},"/x",nullptr);
    replay_case(common_plan_verification_operation::equal,{{"x",2}},{{"x",3}},"/x",2);
    replay_case(common_plan_verification_operation::member,{{"x",{"SE"}}},{{"x",{"NO"}}},"/x",json::array({"SE"}));
    replay_case(common_plan_verification_operation::count,{{"x",{1,2}}},{{"x",{1}}},"/x",2);
    replay_case(common_plan_verification_operation::status,{{"x","done"}},{{"x","pending"}},"/x",json::array({"done"}));
    replay_case(common_plan_verification_operation::coverage,{{"x",json::array({{{"geo","SE"},{"value",2}}})}},
        {{"x",json::array({{{"geo","NO"},{"value",2}}})}},"/x",{{"geo","SE"}},{{"geo","geo"}});
    replay_case(common_plan_verification_operation::dimension_membership,{{"x",{{"geo","SE"}}}},{{"x",{{"geo","NO"}}}},"/x",
        json::array({{{"artifact_kind","Value"},{"constraint_region",0},{"key_include","true"},{"region_include","true"},
            {"dimension_id","geo"},{"code","SE"}}}),{{"geo","geo"}});

    {
        common_plan_state saved;saved.workflow_definition.emplace();
        saved.workflow_definition->workflow_ref="workflow://bound-reader";saved.workflow_definition->workflow_revision="v1";
        common_plan_verification_check check;check.id="allowed";check.tool_name="test.tool";check.operation=common_plan_verification_operation::member;
        check.left.source="arguments";check.left.pointer="/selected";check.right.source="arguments";check.right.pointer="/allowed";check.right.dataset_rows=true;
        saved.workflow_definition->verification_checks={check};
        common_agent_request source;source.grounding_dataset_reader=[](const auto &,json & rows,std::string &){rows=json::array({"SE"});return true;};
        const json args={{"selected","SE"},{"allowed","dataset://allowed"}};json replay;
        CHECK_CONTRACT(common_agent_collect_workflow_learning_checks(source,saved,common_plan_verification_phase::before_tool,
            "s",args.dump(),"{}",replay,"test.tool").passed && replay.size()==1);
        CHECK_CONTRACT(common_agent_replay_workflow_learning_check(replay[0],args,json::object())=="passed");
        auto changed=args;changed["allowed"]="dataset://other";
        CHECK_CONTRACT(common_agent_replay_workflow_learning_check(replay[0],changed,json::object())=="unknown");
        CHECK_CONTRACT(!common_agent_collect_workflow_learning_checks({},saved,common_plan_verification_phase::before_tool,
            "s",args.dump(),"{}",replay,"test.tool").passed && replay.empty());
    }

}
