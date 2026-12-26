#include "agent/adaptation/flydelta/oracles/dataset-operation.h"
#include "agent/adaptation/flydelta/oracles/astar-proposer.h"
#include "agent/adaptation/flydelta/oracles/suite.h"
#include "agent/adaptation/flydelta/oracles/tool-contract.h"
#include "agent/adaptation/flydelta/oracles/openapi-operation.h"
#include "agent/adaptation/flydelta/oracles/workflow.h"
#include "agent/adaptation/flydelta/oracles/procedure.h"
#include "agent/adaptation/flydelta/oracles/workflow-proposal.h"
#include "agent/adaptation/flydelta/oracles/blueprint-workflow.h"
#include "agent-openapi-flydelta-oracle.h"
#include "agent/tooling/catalog/tool-catalog.h"
#include "agent/tooling/schema/tool-schema-compact.h"

#include <nlohmann/json.hpp>

#include <string>
#include <utility>
#include <vector>

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (false)

namespace {

common_flydelta_oracle_request aggregate_request(bool applicable = true) {
    common_flydelta_oracle_request request;
    request.oracle_ref = "oracle://test/dataset-operation";
    request.oracle_revision = "v1";
    request.policy_revision = "policy-v1";
    request.concept_key = "dataset.grouped_sum";
    request.behavior_key = "dataset.grouped_sum";
    request.semantic_kind = "dataset_operation";
    request.expected_contract_kind = "semantic_decision";
    request.expected_contract_ref = "flydelta://contract/dataset-operation";
    request.expected_contract_revision = "v1";
    request.expected_contract_fingerprint = "dataset-contract-v1";
    request.applicable = applicable;
    request.expected_decision_available = applicable;
    request.expected_decision.operation = "aggregate";
    request.expected_decision.dataset = "dataset://local/sales";
    request.expected_decision.group_by = {"region"};
    request.expected_decision.aggregate_function = "sum";
    request.expected_decision.aggregate_field = "amount";
    return request;
}

} // namespace

int main() {
    std::string error;
    {
        common_tool_catalog catalog;
        common_tool_bootstrap_result bootstrap;
        CHECK(catalog.bootstrap("analysis", bootstrap, error));
        for (const auto & name : {"data.aggregate", "data.query"}) {
            const auto * definition = catalog.find_definition(name);
            CHECK(definition != nullptr);
            const std::string schema = common_tool_model_input_schema(*definition);
            const std::string arguments = std::string(name) == "data.aggregate"
                ? R"({"dataset":"dataset://local/sales","group_by":["region"],"measures":[{"function":"sum","column":"amount","as":"total"},{"function":"avg","column":"amount","as":"average"}]})"
                : R"({"dataset":"dataset://local/sales","select":["region","amount"],"where":[{"field":"region","operator":"in","value":["north","east"]}],"order_by":[{"field":"amount","direction":"desc"},{"field":"region","direction":"asc"}],"limit":4})";
            common_flydelta_oracle_request typed;
            typed.semantic_kind = "dataset_operation";
            typed.expected_tool_call_available = true;
            typed.expected_tool_call = {name, arguments};
            typed.model_tools = {{name, definition->description, schema, {}}};
            const auto flat = common_render_flat_tool_call(name, schema, arguments, error);
            CHECK(error.empty() && !flat.empty());
            common_flydelta_oracle_result actual;
            CHECK(common_flydelta_dataset_operation_oracle(typed, flat, actual, error));
            CHECK(actual.known && actual.verdict == common_flydelta_oracle_verdict::satisfied);
            const auto canonical = nlohmann::ordered_json{{"name", name},
                {"arguments", nlohmann::ordered_json::parse(arguments)}}.dump();
            CHECK(common_flydelta_dataset_operation_oracle(typed, canonical, actual, error));
            CHECK(actual.known && actual.verdict == common_flydelta_oracle_verdict::satisfied);
            CHECK(actual.progress.assessment_known && actual.progress.regression_known);
            CHECK(actual.progress.target_completed && actual.progress.remaining_goals.empty());
            const auto complete_progress = actual.progress;
            auto partial_arguments = nlohmann::ordered_json::parse(arguments);
            if (std::string(name) == "data.aggregate") partial_arguments["measures"][1]["column"] = "wrong";
            else partial_arguments["limit"] = 3;
            const auto partial_call = nlohmann::ordered_json{{"name", name}, {"arguments", partial_arguments}}.dump();
            CHECK(common_flydelta_dataset_operation_oracle(typed, partial_call, actual, error));
            CHECK(actual.known && actual.verdict == common_flydelta_oracle_verdict::violated);
            CHECK(actual.progress.assessment_known && !actual.progress.remaining_goals.empty());
            CHECK(common_flydelta_progress_strictly_dominates(actual.progress, complete_progress));
            const auto partial_progress = actual.progress;
            const auto partial_dsl = common_render_flat_tool_call(name, schema, partial_arguments.dump(), error);
            CHECK(error.empty());
            CHECK(common_flydelta_dataset_operation_oracle(typed, partial_dsl, actual, error));
            CHECK(actual.progress.satisfied_goals == partial_progress.satisfied_goals);
            CHECK(actual.progress.remaining_goals == partial_progress.remaining_goals);
            CHECK(actual.progress.objective_id == partial_progress.objective_id);
            CHECK(common_flydelta_dataset_operation_oracle(typed, "this is not a tool call", actual, error));
            CHECK(!actual.progress.assessment_known && !actual.progress.regression_known);
            CHECK(!common_flydelta_progress_strictly_dominates(actual.progress, partial_progress));
            common_flydelta_model_tool_contract contract;
            contract.exposed_tool_name = name;
            contract.model_input_schema_json = schema;
            CHECK(common_flydelta_validate_model_tool_text(contract,
                common_agent_tool_output_format::compact_dsl, flat, actual, error));
            CHECK(actual.known && actual.verdict == common_flydelta_oracle_verdict::satisfied);
            CHECK(common_flydelta_dataset_operation_oracle(typed, "open! missing.tool", actual, error));
            CHECK(actual.known && actual.verdict == common_flydelta_oracle_verdict::violated);
            typed.model_tools.clear();
            CHECK(common_flydelta_dataset_operation_oracle(typed, flat, actual, error));
            CHECK(!actual.known && actual.verdict == common_flydelta_oracle_verdict::unknown);
        }
    }
    const auto request = aggregate_request();
    common_flydelta_oracle_result result;
    CHECK(common_flydelta_dataset_operation_oracle(
        request,
        R"({"name":"data.aggregate","arguments":{"dataset":"dataset://local/sales","group_by":["region"],"measure":"amount"}})",
        result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::satisfied);
    CHECK(result.violation_kind == common_flydelta_oracle_violation_kind::none);
    CHECK(result.oracle_revision == "v1");
    CHECK(result.evaluator_ref == "flydelta://evaluator/dataset-operation");
    CHECK(result.evaluator_revision == "v1");
    CHECK(result.checks.size() == 1 &&
        result.checks.front().code == "dataset.semantic_decision" &&
        result.checks.front().verdict == common_flydelta_oracle_verdict::satisfied);
    CHECK(common_flydelta_dataset_operation_oracle(
        request,
        R"({"name":"statistics.describe","arguments":{"dataset":"dataset://local/sales","column":"amount"}})",
        result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::violated);
    CHECK(result.violation_kind == common_flydelta_oracle_violation_kind::wrong_tool);
    CHECK(result.violation_code == "dataset.wrong_operation");
    CHECK(result.checks.size() == 1 &&
        result.checks.front().code == "dataset.wrong_operation");
    // A valid but different dataset operation is still a deterministic
    // violation when it belongs to the semantic-decision IR.
    CHECK(common_flydelta_dataset_operation_oracle(
        request,
        R"({"operation":"filter","dataset":"dataset://local/sales","predicate":"region == north"})",
        result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::violated);
    CHECK(result.violation_kind == common_flydelta_oracle_violation_kind::wrong_tool);
    CHECK(common_flydelta_dataset_operation_oracle(
        request,
        R"({"name":"data.aggregate","arguments":{"dataset":"dataset://local/sales","measure":"amount"}})",
        result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::violated);
    CHECK(result.violation_kind == common_flydelta_oracle_violation_kind::missing_required_grouping);
    CHECK(result.violation_dimensions.size() == 1 &&
        result.violation_dimensions.front() == "grouping");
    CHECK(result.violation_code == "dataset.missing_required_grouping");
    CHECK(common_flydelta_dataset_operation_oracle(
        request, "not valid json", result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::violated);
    CHECK(result.violation_kind == common_flydelta_oracle_violation_kind::unattributable);
    CHECK(common_flydelta_dataset_operation_oracle(
        aggregate_request(false), "not applicable", result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::not_applicable);
    CHECK(result.violation_kind == common_flydelta_oracle_violation_kind::none);

    const auto default_registry = common_flydelta_make_default_oracle_registry();
    CHECK(default_registry.evaluators.size() == 1);
    CHECK(common_flydelta_oracle_evaluate(
        default_registry, request,
        R"({"name":"data.aggregate","arguments":{"dataset":"dataset://local/sales","group_by":["region"],"measure":"amount"}})",
        result, error));
    CHECK(result.known && result.verdict == common_flydelta_oracle_verdict::satisfied);
    CHECK(result.evaluator_ref == "flydelta://evaluator/dataset-operation");

    common_flydelta_oracle_registry scoped_registry;
    CHECK(common_flydelta_register_oracle_evaluator(scoped_registry, {
        common_flydelta_oracle_strength::host_supported,
        "flydelta://evaluator/test-host",
        "v1",
        "host_dataset",
        "host_contract",
        "host://dataset-contract",
        "v1",
        [](const common_flydelta_oracle_request & host_request,
                const std::string & host_observed,
                common_flydelta_oracle_result & host_result,
                std::string & host_error) {
            host_error.clear();
            if (host_request.semantic_kind != "host_dataset") return false;
            host_result = {};
            host_result.known = host_observed == "host-verified";
            host_result.verdict = host_result.known
                ? common_flydelta_oracle_verdict::satisfied
                : common_flydelta_oracle_verdict::unknown;
            host_result.oracle_ref = "oracle://test/host-dataset";
            return true;
        },
    }, error));
    common_flydelta_oracle_request scoped_request;
    scoped_request.semantic_kind = "host_dataset";
    scoped_request.expected_contract_kind = "host_contract";
    scoped_request.expected_contract_ref = "host://dataset-contract";
    scoped_request.expected_contract_revision = "v1";
    scoped_request.oracle_revision = "v1";
    CHECK(common_flydelta_oracle_evaluate(
        scoped_registry, scoped_request, "host-verified", result, error));
    CHECK(result.known && result.strength == common_flydelta_oracle_strength::host_supported);
    CHECK(result.evaluator_ref == "flydelta://evaluator/test-host");

    common_flydelta_oracle_request wrong_contract = scoped_request;
    wrong_contract.expected_contract_ref = "host://other-contract";
    CHECK(!common_flydelta_oracle_evaluate(
        scoped_registry, wrong_contract, "host-verified", result, error));
    CHECK(error.find("no registered Oracle evaluator") != std::string::npos);
    common_flydelta_oracle_request wrong_contract_revision = scoped_request;
    wrong_contract_revision.expected_contract_revision = "v2";
    CHECK(!common_flydelta_oracle_evaluate(
        scoped_registry, wrong_contract_revision, "host-verified", result, error));

    common_flydelta_oracle_registry ambiguous_registry;
    const auto host_registration = common_flydelta_oracle_evaluator_registration{
        common_flydelta_oracle_strength::host_supported,
        "flydelta://evaluator/ambiguous-a",
        "v1",
        "host_dataset",
        "host_contract",
        "host://dataset-contract",
        "v1",
        [](const common_flydelta_oracle_request &, const std::string &,
                common_flydelta_oracle_result & host_result, std::string & host_error) {
            host_error.clear();
            host_result = {};
            host_result.known = true;
            host_result.verdict = common_flydelta_oracle_verdict::satisfied;
            return true;
        },
    };
    CHECK(common_flydelta_register_oracle_evaluator(
        ambiguous_registry, host_registration, error));
    auto second_registration = host_registration;
    second_registration.evaluator_ref = "flydelta://evaluator/ambiguous-b";
    second_registration.evaluator_revision = "v2";
    CHECK(common_flydelta_register_oracle_evaluator(
        ambiguous_registry, second_registration, error));
    common_flydelta_oracle_request ambiguous_request = scoped_request;
    ambiguous_request.oracle_revision.clear();
    CHECK(!common_flydelta_oracle_evaluate(
        ambiguous_registry, ambiguous_request, "host-verified", result, error));
    CHECK(error.find("ambiguous") != std::string::npos);

    common_flydelta_oracle_evaluator_chain evaluators;
    evaluators.deterministic = common_flydelta_dataset_operation_oracle;
    evaluators.host_supported = [](
            const common_flydelta_oracle_request & host_request,
            const std::string & observed,
            common_flydelta_oracle_result & host_result,
            std::string & host_error) {
        host_error.clear();
        if (host_request.semantic_kind != "host_dataset") return false;
        host_result = {};
        host_result.known = observed == "host-verified";
        host_result.verdict = host_result.known
            ? common_flydelta_oracle_verdict::satisfied
            : common_flydelta_oracle_verdict::unknown;
        host_result.confidence = host_result.known ? 0.9f : 0.0f;
        host_result.oracle_ref = "oracle://test/host-dataset";
        host_result.reason = host_result.known ? "host callback verified" : "host callback unresolved";
        return true;
    };
    common_flydelta_oracle_request host_request;
    host_request.semantic_kind = "host_dataset";
    CHECK(common_flydelta_oracle_evaluate(
        evaluators, host_request, "host-verified", result, error));
    CHECK(result.known && result.strength == common_flydelta_oracle_strength::host_supported);

    common_flydelta_oracle_probe target;
    target.probe_id = "target";
    target.kind = common_flydelta_oracle_probe_kind::target;
    target.request = request;
    target.expected_verdict = common_flydelta_oracle_verdict::satisfied;
    common_flydelta_oracle_probe control;
    control.probe_id = "control";
    control.kind = common_flydelta_oracle_probe_kind::control;
    control.request = aggregate_request(false);
    control.expected_verdict = common_flydelta_oracle_verdict::not_applicable;
    common_flydelta_oracle_suite_request suite_request;
    suite_request.probes = {target, control};
    suite_request.registry = common_flydelta_make_default_oracle_registry();
    suite_request.runner = [](
            const common_flydelta_oracle_probe & probe,
            bool candidate,
            std::string & observed,
            std::string & runner_error) {
        runner_error.clear();
        if (probe.kind == common_flydelta_oracle_probe_kind::control) {
            observed = "control output";
        } else if (candidate) {
            observed = R"({"operation":"aggregate","dataset":"dataset://local/sales","group_by":["region"],"measure":"amount"})";
        } else {
            observed = R"({"operation":"filter","dataset":"dataset://local/sales","predicate":"region == north"})";
        }
        return true;
    };
    common_flydelta_oracle_suite_result suite;
    CHECK(common_flydelta_run_oracle_suite(suite_request, suite, error));
    CHECK(suite.semantically_helped && suite.safe_to_continue);
    CHECK(suite.intervention_gain > 0.49f && suite.control_retention == 1.0f);
    CHECK(suite.probes.size() == 2);
    CHECK(suite.probes.front().baseline.evaluator_ref ==
        "flydelta://evaluator/dataset-operation");
    CHECK(suite.probes.front().candidate.evaluator_revision == "v1");

    common_flydelta_astar_request astar;
    astar.start_state = "start";
    astar.goal_state = "goal";
    astar.max_expansions = 8;
    astar.max_path_length = 4;
    astar.expand = [](const std::string & state,
            std::vector<common_flydelta_astar_successor> & successors,
            std::string & astar_error) {
        astar_error.clear();
        if (state == "start") successors.push_back({"middle", "advance", 1.0f, 1.0f});
        if (state == "middle") successors.push_back({"goal", "finish", 1.0f, 0.0f});
        return true;
    };
    common_flydelta_astar_result astar_result;
    CHECK(common_flydelta_astar_propose(astar, astar_result, error));
    CHECK(astar_result.status == common_flydelta_astar_status::found && astar_result.found &&
        astar_result.states.size() == 3 && astar_result.actions.size() == 2);
    CHECK(astar_result.total_cost == 2.0f);

    common_flydelta_astar_request no_path = astar;
    no_path.goal_state = "missing";
    no_path.max_expansions = 8;
    common_flydelta_astar_result no_path_result;
    CHECK(common_flydelta_astar_propose(no_path, no_path_result, error));
    CHECK(!no_path_result.found && !no_path_result.exhausted &&
        no_path_result.status == common_flydelta_astar_status::frontier_exhausted);

    common_flydelta_astar_request budget = astar;
    budget.max_expansions = 1;
    common_flydelta_astar_result budget_result;
    CHECK(common_flydelta_astar_propose(budget, budget_result, error));
    CHECK(!budget_result.found && budget_result.exhausted &&
        budget_result.status == common_flydelta_astar_status::budget_exhausted);

    common_flydelta_astar_request invalid_successor = astar;
    invalid_successor.expand = [](const std::string &,
            std::vector<common_flydelta_astar_successor> & successors,
            std::string & astar_error) {
        astar_error.clear();
        successors.push_back({"bad", "bad", -1.0f, 0.0f});
        return true;
    };
    common_flydelta_astar_result invalid_successor_result;
    CHECK(!common_flydelta_astar_propose(invalid_successor, invalid_successor_result, error));
    CHECK(invalid_successor_result.status == common_flydelta_astar_status::expansion_failed);

    common_flydelta_oracle_suite_report durable_report;
    durable_report.id = "flydelta://oracle-suite/test-report";
    durable_report.candidate_id = "flydelta://candidate/test";
    durable_report.evaluation_revision = "evaluation:test-v1";
    durable_report.model_profile_id = "model:test";
    durable_report.oracle_ref = "flydelta://oracle/dataset-operation";
    durable_report.oracle_revision = "v1";
    durable_report.policy_revision = "policy-v1";
    durable_report.observations.push_back({
        "fixture-report", "intended", "fixture-target", "verifier-v1",
        "semantic_decision", "flydelta://contract/dataset-operation", "v1",
        "dataset-contract-v1", "helped", false, false, true, true,
        "flydelta://evaluator/dataset-operation",
        "flydelta://evaluator/dataset-operation"});
    durable_report.baseline_success_rate = 0.0f;
    durable_report.candidate_success_rate = 1.0f;
    durable_report.intervention_gain = 1.0f;
    durable_report.control_retention = 1.0f;
    durable_report.semantically_helped = true;
    durable_report.safe_to_continue = true;
    CHECK(common_flydelta_oracle_suite_report_validate(durable_report, error));
    common_flydelta_oracle_suite_report reloaded_report;
    CHECK(common_flydelta_oracle_suite_report_from_json(
        common_flydelta_oracle_suite_report_to_json(durable_report),
        reloaded_report, error));
    CHECK(reloaded_report.id == durable_report.id);
    CHECK(reloaded_report.observations.size() == 1);
    CHECK(reloaded_report.intervention_gain == 1.0f);
    CHECK(reloaded_report.observations.front().expected_contract_ref ==
        "flydelta://contract/dataset-operation");
    CHECK(reloaded_report.observations.front().candidate_evaluator_ref ==
        "flydelta://evaluator/dataset-operation");

    common_flydelta_model_tool_contract tool_contract;
    tool_contract.provider_ref = "openapi://openalex";
    tool_contract.exposed_tool_name = "openalex.listWorks";
    tool_contract.contract_ref = "tool://openalex/listWorks";
    tool_contract.contract_revision = "v3";
    tool_contract.contract_fingerprint = "sha256:model-facing-list-works";
    tool_contract.model_input_schema_json = R"({
        "type":"object",
        "additionalProperties":false,
        "required":["search","select"],
        "properties":{
            "search":{"type":"string","minLength":1},
            "select":{"type":"string","minLength":1},
            "per_page":{"type":"integer","minimum":1,"maximum":100}
        }
    })";
    tool_contract.host_input_schema_json = tool_contract.model_input_schema_json;

    common_flydelta_oracle_result tool_result;
    CHECK(common_flydelta_validate_model_tool_text(
        tool_contract,
        common_agent_tool_output_format::jsonl,
        R"({"tool":"openalex.listWorks","arguments":{"search":"machine learning","select":"id, display_name","per_page":1}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied);
    CHECK(tool_result.normalized_arguments_json.find("machine learning") != std::string::npos);

    CHECK(common_flydelta_validate_model_tool_text(
        tool_contract,
        common_agent_tool_output_format::compact_dsl,
        R"(open! openalex.listWorks search="machine learning" select="id, display_name" per_page=1)",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied);

    CHECK(common_flydelta_validate_model_tool_text(
        tool_contract,
        common_agent_tool_output_format::jsonl,
        R"({"tool":"openalex.listWorks","arguments":{"search":"machine learning"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "tool.missing_required_parameter");

    CHECK(common_flydelta_validate_model_tool_text(
        tool_contract,
        common_agent_tool_output_format::jsonl,
        R"({"tool":"openalex.listWorks","arguments":{"search":"machine learning","select":"id","unexpected":true}})",
        tool_result, error));
    CHECK(tool_result.violation_code == "tool.unknown_argument");

    CHECK(common_flydelta_validate_model_tool_text(
        tool_contract,
        common_agent_tool_output_format::jsonl,
        R"({"tool":"openalex.getAuthor","arguments":{"search":"machine learning","select":"id"}})",
        tool_result, error));
    CHECK(tool_result.violation_code == "tool.unknown_tool");

    CHECK(common_flydelta_validate_model_tool_text(
        tool_contract,
        common_agent_tool_output_format::compact_dsl,
        "open! openalex.listWorks search=",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.violation_code == "tool.malformed_call");

    common_flydelta_oracle_registry tool_registry;
    CHECK(common_flydelta_register_oracle_evaluator(tool_registry, {
        common_flydelta_oracle_strength::host_supported,
        "flydelta://evaluator/tool-contract",
        "v1",
        "tool_contract",
        "model_facing_tool_contract",
        tool_contract.contract_ref,
        tool_contract.contract_revision,
        common_flydelta_make_tool_contract_oracle(tool_contract),
    }, error));
    common_flydelta_oracle_request tool_request;
    tool_request.oracle_ref = "oracle://test/tool-contract";
    tool_request.oracle_revision = "v1";
    tool_request.semantic_kind = "tool_contract";
    tool_request.expected_contract_kind = "model_facing_tool_contract";
    tool_request.expected_contract_ref = tool_contract.contract_ref;
    tool_request.expected_contract_revision = tool_contract.contract_revision;
    tool_request.observed_format = "compact_dsl";
    CHECK(common_flydelta_oracle_evaluate(
        tool_registry,
        tool_request,
        R"(open! openalex.listWorks search="machine learning" select="id, display_name" per_page=1)",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied &&
        tool_result.evaluator_ref == "flydelta://evaluator/tool-contract");

    common_flydelta_openapi_operation_contract openapi_contract;
    openapi_contract.tool = tool_contract;
    openapi_contract.tool.contract_ref = "openapi://openalex/v1/operation/listWorks";
    openapi_contract.tool.contract_revision = "openapi-v1";
    openapi_contract.provider_id = "openalex";
    openapi_contract.operation_id = "listWorks";
    openapi_contract.method = "get";
    openapi_contract.path = "/works";
    openapi_contract.query_parameters = {"search", "select", "per_page"};
    openapi_contract.host_required_parameters = {"search", "select"};

    common_flydelta_oracle_registry openapi_registry;
    CHECK(common_flydelta_register_oracle_evaluator(openapi_registry, {
        common_flydelta_oracle_strength::host_supported,
        "flydelta://evaluator/openapi-operation",
        "v1",
        "openapi_operation",
        "openapi_operation_contract",
        openapi_contract.tool.contract_ref,
        openapi_contract.tool.contract_revision,
        common_flydelta_make_openapi_operation_oracle(openapi_contract),
    }, error));
    common_flydelta_oracle_request openapi_request;
    openapi_request.oracle_ref = "oracle://test/openapi-operation";
    openapi_request.oracle_revision = "v1";
    openapi_request.semantic_kind = "openapi_operation";
    openapi_request.expected_contract_kind = "openapi_operation_contract";
    openapi_request.expected_contract_ref = openapi_contract.tool.contract_ref;
    openapi_request.expected_contract_revision = openapi_contract.tool.contract_revision;
    openapi_request.observed_format = "jsonl";
    CHECK(common_flydelta_oracle_evaluate(
        openapi_registry,
        openapi_request,
        R"({"tool":"openalex.listWorks","arguments":{"search":"machine learning","select":"id, display_name","per_page":1}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied &&
        tool_result.checks.size() >= 5);

    CHECK(common_flydelta_oracle_evaluate(
        openapi_registry,
        openapi_request,
        R"({"name":"openalex.listWorks","arguments":{"search":"machine learning","select":"id, display_name","per_page":1}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied);

    CHECK(common_flydelta_oracle_evaluate(
        openapi_registry,
        openapi_request,
        R"({"tool":"openalex.getAuthor","arguments":{"search":"machine learning","select":"id"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "openapi.wrong_operation");

    CHECK(common_flydelta_oracle_evaluate(
        openapi_registry,
        openapi_request,
        R"({"tool":"other.listWorks","arguments":{"search":"machine learning","select":"id"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "openapi.wrong_provider");

    CHECK(common_flydelta_oracle_evaluate(
        openapi_registry,
        openapi_request,
        R"({"tool":"openalex.listWorks","arguments":{"search":"machine learning"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "openapi.missing_required_parameter");

    agent_openapi_catalog catalog;
    catalog.provider_id = "openalex";
    catalog.prefix = "openalex";
    agent_openapi_operation catalog_operation;
    catalog_operation.operation_id = "listWorks";
    catalog_operation.method = "GET";
    catalog_operation.path = "/works";
    catalog_operation.input_schema_json =
        R"({"type":"object","properties":{"search":{"type":"string"},"select":{"type":"string"}},"required":["search"]})";
    catalog_operation.host_required_parameters = {"search"};
    catalog.operations.push_back(catalog_operation);

    common_flydelta_oracle_registry catalog_registry;
    CHECK(register_agent_openapi_flydelta_oracles(
        catalog, catalog_registry, "openapi-v1", error));
    CHECK(catalog_registry.evaluators.size() == 1);
    common_flydelta_oracle_request catalog_request;
    catalog_request.oracle_ref =
        "flydelta://evaluator/openapi/openalex/listWorks";
    catalog_request.oracle_revision = "openapi-v1";
    catalog_request.semantic_kind = "openapi_operation";
    catalog_request.expected_contract_kind = "openapi_operation_contract";
    catalog_request.expected_contract_ref =
        "openapi://openalex/operation/listWorks";
    catalog_request.expected_contract_revision = "openapi-v1";
    CHECK(common_flydelta_oracle_evaluate(
        catalog_registry, catalog_request,
        R"({"name":"openalex.listWorks","arguments":{"search":"climate"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied &&
        tool_result.checks.size() >= 5);

    // Eurostat exercises the same host OpenAPI Oracle through a different
    // contract shape: the required model-facing value is a path parameter,
    // while the dataset filters remain optional query parameters. This is a
    // model-free contract test; the opt-in live smoke remains responsible for
    // validating the JSON-stat HTTP response.
    agent_openapi_catalog eurostat_catalog;
    eurostat_catalog.provider_id = "eurostat-statistics";
    eurostat_catalog.prefix = "eurostat";
    agent_openapi_operation eurostat_operation;
    eurostat_operation.operation_id = "getData";
    eurostat_operation.method = "GET";
    eurostat_operation.path = "/data/{datasetCode}";
    eurostat_operation.input_schema_json =
        R"({"type":"object","properties":{"datasetCode":{"type":"string"},"lang":{"type":"string"},"geo":{"type":"string"},"time":{"type":"string"}},"required":["datasetCode"]})";
    eurostat_operation.path_parameters = {"datasetCode"};
    eurostat_operation.query_parameters = {"lang", "geo", "time"};
    eurostat_operation.host_required_parameters = {"datasetCode"};
    eurostat_operation.read_only = true;
    eurostat_operation.access = agent_openapi_access::read;
    eurostat_catalog.operations.push_back(eurostat_operation);

    common_flydelta_oracle_registry eurostat_registry;
    CHECK(register_agent_openapi_flydelta_oracles(
        eurostat_catalog, eurostat_registry, "openapi-v1", error));
    CHECK(eurostat_registry.evaluators.size() == 1);
    common_flydelta_oracle_request eurostat_request;
    eurostat_request.oracle_ref =
        "flydelta://evaluator/openapi/eurostat-statistics/getData";
    eurostat_request.oracle_revision = "openapi-v1";
    eurostat_request.semantic_kind = "openapi_operation";
    eurostat_request.expected_contract_kind = "openapi_operation_contract";
    eurostat_request.expected_contract_ref =
        "openapi://eurostat-statistics/operation/getData";
    eurostat_request.expected_contract_revision = "openapi-v1";

    CHECK(common_flydelta_oracle_evaluate(
        eurostat_registry, eurostat_request,
        R"({"name":"eurostat.getData","arguments":{"datasetCode":"DEMO_R_D3DENS","lang":"EN","geo":"SE","time":"2020"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied &&
        tool_result.checks.size() >= 5);

    CHECK(common_flydelta_oracle_evaluate(
        eurostat_registry, eurostat_request,
        R"({"name":"eurostat.getData","arguments":{"lang":"EN","geo":"SE","time":"2020"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "openapi.missing_required_parameter");

    CHECK(common_flydelta_oracle_evaluate(
        eurostat_registry, eurostat_request,
        R"({"name":"other.getData","arguments":{"datasetCode":"DEMO_R_D3DENS"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "openapi.wrong_provider");

    CHECK(common_flydelta_oracle_evaluate(
        eurostat_registry, eurostat_request,
        R"({"name":"eurostat.listData","arguments":{"datasetCode":"DEMO_R_D3DENS"}})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "openapi.wrong_operation");

    common_flydelta_workflow_contract workflow_contract;
    workflow_contract.workflow_ref = "workflow://dataset/inspect_named";
    workflow_contract.workflow_revision = "workflow-v1";
    workflow_contract.workflows = common_generate_tool_workflow_index();
    workflow_contract.selected_workflow_ids = {"dataset.inspect_named"};
    workflow_contract.applicability_fingerprint = "dataset-tools-v1";
    common_flydelta_oracle_registry workflow_registry;
    CHECK(common_flydelta_register_oracle_evaluator(workflow_registry, {
        common_flydelta_oracle_strength::deterministic,
        "flydelta://evaluator/workflow",
        "v1",
        "tool_workflow",
        "tool_workflow_contract",
        workflow_contract.workflow_ref,
        workflow_contract.workflow_revision,
        common_flydelta_make_workflow_oracle(workflow_contract),
    }, error));
    common_flydelta_oracle_request workflow_request;
    workflow_request.oracle_ref = "oracle://test/workflow";
    workflow_request.oracle_revision = "v1";
    workflow_request.semantic_kind = "tool_workflow";
    workflow_request.expected_contract_kind = "tool_workflow_contract";
    workflow_request.expected_contract_ref = workflow_contract.workflow_ref;
    workflow_request.expected_contract_revision = workflow_contract.workflow_revision;

    CHECK(common_flydelta_oracle_evaluate(
        workflow_registry, workflow_request,
        R"({"stage":"plan","steps":[{"tool":"dataset.select","arguments":"{\"name\":\"sales\"}"},{"tool":"dataset.inspect","arguments":"{\"dataset\":\"$source.dataset\"}"}]})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied);

    CHECK(common_flydelta_oracle_evaluate(
        workflow_registry, workflow_request,
        R"({"stage":"plan","steps":[{"tool":"dataset.inspect","arguments":"{\"dataset\":\"$source.dataset\"}"},{"tool":"dataset.select","arguments":"{\"name\":\"sales\"}"}]})",
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "workflow.required_producer_missing");

    common_tool_workflow_validation_result workflow_not_applicable;
    CHECK(common_evaluate_tool_workflow_plan(
        workflow_contract.workflows, {}, {}, workflow_not_applicable, error));
    CHECK(workflow_not_applicable.status ==
        common_tool_workflow_validation_status::not_applicable);

    CHECK(common_flydelta_oracle_evaluate(
        workflow_registry, workflow_request, "not canonical workflow json",
        tool_result, error));
    CHECK(!tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::unknown);

    common_flydelta_procedure_contract procedure_contract;
    procedure_contract.procedure_ref = "procedure://dataset/inspect-and-summarize";
    procedure_contract.procedure_revision = "procedure-v1";
    procedure_contract.blueprint_ref = "blueprint://dataset-inspect-summarize";
    procedure_contract.blueprint_revision = "default@v1";
    procedure_contract.workflow = workflow_contract;
    procedure_contract.workflow.required_terminal_tools = {
        "dataset.inspect", "data.aggregate"};
    common_flydelta_oracle_registry procedure_registry;
    CHECK(common_flydelta_register_oracle_evaluator(procedure_registry, {
        common_flydelta_oracle_strength::host_supported,
        "flydelta://evaluator/procedure",
        "v1",
        "procedure_blueprint",
        "procedure_contract",
        procedure_contract.procedure_ref,
        procedure_contract.procedure_revision,
        common_flydelta_make_procedure_oracle(procedure_contract),
    }, error));
    common_flydelta_oracle_request procedure_request;
    procedure_request.oracle_ref = "oracle://test/procedure";
    procedure_request.oracle_revision = "v1";
    procedure_request.semantic_kind = "procedure_blueprint";
    procedure_request.expected_contract_kind = "procedure_contract";
    procedure_request.expected_contract_ref = procedure_contract.procedure_ref;
    procedure_request.expected_contract_revision = procedure_contract.procedure_revision;
    const std::string procedure_observation =
        R"({"procedure_ref":"procedure://dataset/inspect-and-summarize","blueprint_ref":"blueprint://dataset-inspect-summarize","stage":"execution","steps":[{"tool":"dataset.select","arguments":"{}"},{"tool":"dataset.inspect","arguments":"{}"}]})";
    CHECK(common_flydelta_oracle_evaluate(
        procedure_registry, procedure_request, procedure_observation,
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied &&
        tool_result.evaluator_ref == "flydelta://evaluator/procedure");
    const auto wrong_blueprint =
        R"({"procedure_ref":"procedure://dataset/inspect-and-summarize","blueprint_ref":"blueprint://other","stage":"execution","steps":[{"tool":"dataset.select","arguments":"{}"},{"tool":"dataset.inspect","arguments":"{}"}]})";
    CHECK(common_flydelta_oracle_evaluate(
        procedure_registry, procedure_request, wrong_blueprint,
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::violated &&
        tool_result.violation_code == "procedure.wrong_blueprint");

    common_flydelta_workflow_proposal_request proposal_request;
    proposal_request.proposal_id = "proposal://dataset/inspect-v1";
    proposal_request.blueprint_ref = procedure_contract.blueprint_ref;
    proposal_request.blueprint_revision = procedure_contract.blueprint_revision;
    proposal_request.workflow_ref = workflow_contract.workflow_ref;
    proposal_request.workflow_revision = workflow_contract.workflow_revision;
    proposal_request.start_state = "source-unselected";
    proposal_request.goal_state = "source-inspected";
    proposal_request.max_expansions = 8;
    proposal_request.max_path_length = 4;
    proposal_request.expand = [](const std::string & state,
            std::vector<common_flydelta_astar_successor> & successors,
            std::string & proposal_error) {
        proposal_error.clear();
        if (state == "source-unselected") {
            successors.push_back({"source-selected", "select-source", 1.0f, 1.0f});
        } else if (state == "source-selected") {
            successors.push_back({"source-inspected", "inspect-source", 1.0f, 0.0f});
        }
        return true;
    };
    proposal_request.materialize = [](const std::vector<std::string> &,
            const std::vector<std::string> & actions,
            std::vector<common_tool_workflow_step_view> & steps,
            std::string & proposal_error) {
        proposal_error.clear();
        if (actions == std::vector<std::string>{"select-source", "inspect-source"}) {
            steps = {
                {"dataset.select", "{}"},
                {"dataset.inspect", "{}"},
            };
            return true;
        }
        proposal_error = "unexpected workflow action path";
        return false;
    };
    common_flydelta_workflow_proposal proposal;
    CHECK(common_flydelta_propose_workflow_path(proposal_request, proposal, error));
    CHECK(proposal.proposed && proposal.status == common_flydelta_astar_status::found &&
        proposal.search.actions.size() == 2 && proposal.canonical_steps.size() == 2);
    CHECK(proposal.graph_revision.empty());
    const std::string proposed_observation =
        R"({"procedure_ref":"procedure://dataset/inspect-and-summarize","blueprint_ref":"blueprint://dataset-inspect-summarize","stage":"execution","steps":[{"tool":"dataset.select","arguments":"{}"},{"tool":"dataset.inspect","arguments":"{}"}]})";
    // A* only proposes; the resulting host-canonical view still has to pass
    // the Procedure/Blueprint Oracle before it can become evidence.
    CHECK(common_flydelta_oracle_evaluate(
        procedure_registry, procedure_request, proposed_observation,
        tool_result, error));
    CHECK(tool_result.known && tool_result.verdict == common_flydelta_oracle_verdict::satisfied);

    common_flydelta_dataset_blueprint_request dataset_request;
    dataset_request.proposal_id = "proposal://dataset-inspect-summarize";
    dataset_request.blueprint_ref = "blueprint://dataset-inspect-summarize";
    dataset_request.blueprint_revision = "default@v1";
    dataset_request.graph_revision = "dataset-graph@v1";
    dataset_request.workflow_ref = workflow_contract.workflow_ref;
    dataset_request.workflow_revision = workflow_contract.workflow_revision;
    dataset_request.dataset_ref = "dataset://local/sales";
    dataset_request.dataset_name = "sales";
    dataset_request.terminal_tool = "data.aggregate";
    dataset_request.terminal_arguments_json =
        R"({"dataset":"dataset://local/sales","group_by":["region"],"measure":"amount"})";
    common_flydelta_workflow_proposal dataset_proposal;
    CHECK(common_flydelta_propose_dataset_blueprint_workflow(
        dataset_request, dataset_proposal, error));
    CHECK(dataset_proposal.proposed && dataset_proposal.state_refs.size() == 4 &&
        dataset_proposal.transition_refs.size() == 3 &&
        dataset_proposal.graph_revision == "dataset-graph@v1" &&
        dataset_proposal.binding_refs == std::vector<std::string>{"dataset://local/sales"} &&
        !dataset_proposal.path_fingerprint.empty());
    CHECK(dataset_proposal.canonical_steps.size() == 3 &&
        dataset_proposal.canonical_steps[0].tool_name == "dataset.select" &&
        dataset_proposal.canonical_steps[1].tool_name == "dataset.inspect" &&
        dataset_proposal.canonical_steps[2].tool_name == "data.aggregate");

    auto selected_request=dataset_request;selected_request.source_selected=true;
    common_flydelta_workflow_proposal selected_proposal;
    CHECK(common_flydelta_propose_dataset_blueprint_workflow(selected_request,selected_proposal,error));
    CHECK(selected_proposal.proposed && selected_proposal.canonical_steps.size()==2 &&
        selected_proposal.canonical_steps.front().tool_name=="dataset.inspect");
    selected_request.schema_known=true;
    CHECK(common_flydelta_propose_dataset_blueprint_workflow(selected_request,selected_proposal,error));
    CHECK(selected_proposal.canonical_steps.size()==1 && selected_proposal.canonical_steps.front().tool_name=="data.aggregate");
    dataset_request.schema_known = true;
    common_flydelta_workflow_proposal cached_schema_proposal;
    CHECK(common_flydelta_propose_dataset_blueprint_workflow(
        dataset_request, cached_schema_proposal, error));
    CHECK(cached_schema_proposal.canonical_steps.size() == 2 &&
        cached_schema_proposal.canonical_steps[0].tool_name == "dataset.select" &&
        cached_schema_proposal.canonical_steps[1].tool_name == "data.aggregate");
    CHECK(cached_schema_proposal.path_fingerprint != dataset_proposal.path_fingerprint);

    const std::vector<std::pair<std::string, std::string>> data_operations = {
        {"data.query", R"({"dataset":"dataset://local/sales","select":["region"]})"},
        {"data.filter", R"({"dataset":"dataset://local/sales","conditions":[{"column":"region","op":"eq","value":"west"}]})"},
        {"data.aggregate", R"({"dataset":"dataset://local/sales","group_by":["region"],"measures":[{"function":"sum","column":"amount"}]})"},
        {"data.join", R"({"left":"dataset://local/sales","right":"dataset://local/targets","on":[{"left":"region","right":"region"}]})"},
        {"data.transform", R"({"dataset":"dataset://local/sales","operations":[{"type":"rename","from":"region","to":"sales_region"}]})"},
    };
    for (const auto & operation : data_operations) {
        auto operation_request = dataset_request;
        operation_request.terminal_tool = operation.first;
        operation_request.terminal_arguments_json = operation.second;
        if (operation.first == "data.join") {
            operation_request.second_dataset_ref = "dataset://local/targets";
            operation_request.second_dataset_name = "targets";
            operation_request.second_schema_known = true;
        }
        common_flydelta_workflow_proposal operation_proposal;
        CHECK(common_flydelta_propose_dataset_blueprint_workflow(
            operation_request, operation_proposal, error));
        CHECK(operation_proposal.proposed && !operation_proposal.canonical_steps.empty() &&
            operation_proposal.canonical_steps.back().tool_name == operation.first);
        if (operation.first == "data.join") {
            CHECK(operation_proposal.binding_refs == std::vector<std::string>({
                "dataset://local/sales", "dataset://local/targets"}));
            operation_request.schema_known = false;
            operation_request.second_schema_known = false;
            operation_request.max_path_length = 8;
            common_flydelta_workflow_proposal inspect_both_proposal;
            CHECK(common_flydelta_propose_dataset_blueprint_workflow(
                operation_request, inspect_both_proposal, error));
            CHECK(inspect_both_proposal.proposed &&
                inspect_both_proposal.canonical_steps.size() == 5 &&
                inspect_both_proposal.canonical_steps[2].tool_name == "dataset.inspect" &&
                inspect_both_proposal.canonical_steps[3].tool_name == "dataset.inspect" &&
                inspect_both_proposal.canonical_steps[4].tool_name == "data.join");
        }
    }

    const auto validate_step = [&](const common_tool_workflow_step_view & step,
            const std::string & schema, const std::string & contract_ref) {
        common_flydelta_model_tool_contract contract;
        contract.exposed_tool_name = step.tool_name;
        contract.contract_ref = contract_ref;
        contract.contract_revision = "v1";
        contract.model_input_schema_json = schema;
        common_flydelta_oracle_result step_result;
        std::string step_error;
        const auto observed = std::string("{\"name\":\"") + step.tool_name +
            "\",\"arguments\":" + step.arguments_json + "}";
        return common_flydelta_validate_model_tool_text(
            contract, common_agent_tool_output_format::jsonl, observed,
            step_result, step_error) && step_result.known &&
            step_result.verdict == common_flydelta_oracle_verdict::satisfied;
    };
    CHECK(validate_step(dataset_proposal.canonical_steps[0],
        R"({"type":"object","required":["name"],"properties":{"name":{"type":"string"}},"additionalProperties":false})",
        "tool://dataset.select"));
    CHECK(validate_step(dataset_proposal.canonical_steps[1],
        R"({"type":"object","required":["dataset"],"properties":{"dataset":{"type":"string"}},"additionalProperties":false})",
        "tool://dataset.inspect"));
    CHECK(validate_step(dataset_proposal.canonical_steps[2],
        R"({"type":"object","required":["dataset","group_by","measure"],"properties":{"dataset":{"type":"string"},"group_by":{"type":"array","items":{"type":"string"}},"measure":{"type":"string"}},"additionalProperties":false})",
        "tool://data.aggregate"));

    nlohmann::ordered_json dataset_observation = {
        {"procedure_ref", procedure_contract.procedure_ref},
        {"blueprint_ref", procedure_contract.blueprint_ref},
        {"stage", "execution"},
        {"steps", nlohmann::ordered_json::array()},
    };
    for (const auto & step : dataset_proposal.canonical_steps) {
        dataset_observation["steps"].push_back({
            {"tool", step.tool_name},
            {"arguments", step.arguments_json},
        });
    }
    CHECK(common_flydelta_oracle_evaluate(
        procedure_registry, procedure_request, dataset_observation.dump(),
        tool_result, error));
    CHECK(tool_result.known &&
        tool_result.verdict == common_flydelta_oracle_verdict::satisfied);

    common_plan_state blueprint_instance;
    blueprint_instance.id = "dataset-astar-instance";
    blueprint_instance.session_id = "session-a";
    blueprint_instance.namespace_id = "local";
    blueprint_instance.project_id = "project-a";
    blueprint_instance.kind = common_plan_kind::task;
    blueprint_instance.derived_from_plan_id = "bootstrap:local:project:project-a:blueprint:dataset-inspect-summarize";
    blueprint_instance.goal = "Inspect the dataset and answer from the verified result.";
    blueprint_instance.success_criteria = "The verified dataset operation is used before answering.";
    blueprint_instance.created_at = 42;
    blueprint_instance.updated_at = 42;
    auto materializer = common_flydelta_make_dataset_blueprint_plan_materializer(
        [dataset_request](const common_agent_request &, const common_plan_state &,
                common_flydelta_dataset_blueprint_request & out, std::string & provider_error) {
            provider_error.clear();
            out = dataset_request;
            return true;
        },
        [](const common_flydelta_workflow_proposal & candidate, std::string & verifier_error) {
            verifier_error.clear();
            return candidate.proposed && candidate.canonical_steps.size() == 2;
        });
    common_plan_state materialized;
    CHECK(materializer(
        common_agent_request{}, blueprint_instance, materialized, error) ==
        common_blueprint_materialization_outcome::applied);
    CHECK(materialized.kind == common_plan_kind::task &&
        materialized.steps.size() == 3 &&
        materialized.steps[0].selected_tool &&
        *materialized.steps[0].selected_tool == "dataset.select" &&
        materialized.steps[1].selected_tool &&
        *materialized.steps[1].selected_tool == "data.aggregate" &&
        materialized.steps[2].mode == common_plan_step_mode::final_response &&
        materialized.active_step_id == materialized.steps[0].id);
    auto rejected_materializer = common_flydelta_make_dataset_blueprint_plan_materializer(
        [dataset_request](const common_agent_request &, const common_plan_state &,
                common_flydelta_dataset_blueprint_request & out, std::string & provider_error) {
            provider_error.clear();
            out = dataset_request;
            return true;
        },
        [](const common_flydelta_workflow_proposal &, std::string & verifier_error) {
            verifier_error = "test Oracle rejection";
            return false;
        });
    CHECK(rejected_materializer(
        common_agent_request{}, blueprint_instance, materialized, error) ==
        common_blueprint_materialization_outcome::failed_safely);
    CHECK(error == "test Oracle rejection");

    common_flydelta_dataset_blueprint_request invalid_dataset_request = dataset_request;
    invalid_dataset_request.terminal_tool = "unknown.tool";
    CHECK(!common_flydelta_propose_dataset_blueprint_workflow(
        invalid_dataset_request, dataset_proposal, error));
    CHECK(dataset_proposal.status == common_flydelta_astar_status::invalid_request);
    return 0;
}
