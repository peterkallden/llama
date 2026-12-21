#include "agent/adaptation/flydelta/oracles/dataset-operation.h"
#include "agent/grounding/workflow-learning-contract.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <stdexcept>

using json = nlohmann::ordered_json;

static json verify(const json & row) {
    const auto & spec = row.at("verifier");
    if (spec.value("semantic_kind", "") == "workflow_result_requirement") {
        common_agent_grounding_result checked;
        common_agent_tool_call call;
        if (row.at("parser_valid").get<bool>()) {
            call.name = row.at("tool_call").at("name");
            call.arguments_json = row.at("tool_call").at("arguments").dump();
        }
        if (!common_agent_verify_learning_result_decision(spec,call,checked)) throw std::runtime_error("unsupported workflow learning contract");
        if (!row.at("parser_valid").get<bool>()) return {{"scenario",row.at("scenario")},
            {"known",true},{"passed",false},{"verdict","violated"},{"violation_code","workflow.invalid_call"}};
        return {{"scenario",row.at("scenario")},{"known",true},{"passed",checked.passed},
            {"verdict",checked.passed ? "satisfied" : "violated"},
            {"violation_code",checked.passed ? "" : "workflow.result_requirement"},{"reason",checked.summary}};
    }
    common_flydelta_oracle_request request;
    request.semantic_kind = spec.at("semantic_kind").get<std::string>();
    request.oracle_ref = spec.at("oracle_ref").get<std::string>();
    request.oracle_revision = spec.at("oracle_revision").get<std::string>();
    request.policy_revision = spec.at("oracle_policy_revision").get<std::string>();
    common_flydelta_semantic_decision_status status;
    std::string error;
    if (!common_flydelta_parse_semantic_decision(spec.at("expected_decision").dump(), request.expected_decision, status, error)) {
        throw std::runtime_error("invalid source expected decision: " + error);
    }
    request.expected_decision_available = true;
    common_flydelta_oracle_result result;
    // The native capture already used the production schema-aware DSL parser.
    // Feed its canonical call through the existing FlyDelta semantic oracle.
    const auto observed = row.at("parser_valid").get<bool>() ? row.at("tool_call").dump() : std::string{};
    if (!common_flydelta_dataset_operation_oracle(request, observed, result, error) || !error.empty()) {
        throw std::runtime_error("oracle evaluation failed: " + error);
    }
    return {{"scenario",row.at("scenario")},{"known",result.known},
        {"passed", result.known && result.verdict == common_flydelta_oracle_verdict::satisfied},
        {"verdict",common_flydelta_oracle_verdict_name(result.verdict)},
        {"violation_code",result.violation_code},{"reason",result.reason},
        {"oracle_ref",result.oracle_ref},{"oracle_revision",result.oracle_revision},
        {"policy_revision",result.policy_revision}};
}

int main(int argc, char ** argv) {
    try {
        if (argc != 3) throw std::runtime_error("usage: llama-alc-repair-verify INPUT.json OUTPUT.json");
        std::ifstream input(argv[1], std::ios::binary);
        if (!input || input.seekg(0,std::ios::end).tellg() > 4*1024*1024) throw std::runtime_error("invalid or oversized verification input");
        input.seekg(0); json rows; input >> rows;
        if (!rows.is_array() || rows.empty() || rows.size() > 256) throw std::runtime_error("invalid verification batch");
        json results = json::array();
        for (const auto & row : rows) results.push_back(verify(row));
        std::ofstream output(argv[2]); output << results.dump(2) << '\n'; output.close();
        if (!output) throw std::runtime_error("verification output write failed");
        return 0;
    } catch (const std::exception & error) { std::cerr << error.what() << '\n'; return 1; }
}
