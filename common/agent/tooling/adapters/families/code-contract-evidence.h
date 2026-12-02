#pragma once

#include "agent/tooling/adapters/support/adapter-support.h"

// Categorize only collected observations. Lexical candidates are not AST proofs.
inline void common_code_contract_evidence(common_adapter_json & brief, const common_adapter_json & args) {
    using json = common_adapter_json;
    json declarations = json::array(), assertions = json::array(), validation = json::array(), docs = json::array(), language = json::array();
    json all = json::array(), test_assertions = json::array();
    const auto path = args.at("path").get<std::string>();
    const auto scope = brief.value("function_scope", json::object());
    bool candidate_limit_reached = false;
    auto expression = [&](const json & line, const std::string & evidence, json & output, const std::string & kind, const std::string & source_path = {}) {
        if (output.size() >= 64) { candidate_limit_reached = true; return; }
        output.push_back({{"kind", kind}, {"path", source_path.empty() ? path : source_path}, {"source_line", line}, {"evidence_ref", evidence},
            {"interpretation", "Lexical source candidate; active compilation, macro expansion and behavioral invariants are not established."}});
    };
    bool collected_source = false;
    for (const auto & entry : brief["evidence"]) {
        if (entry["tool"] == "code.symbols") {
            for (const auto & item : entry["observation"].value("items", json::array())) {
                if (item.value("path", std::string{}) != path) continue;
                if (scope.value("status", std::string{}) == "provider_extent" &&
                        (!item.contains("function_extent") || item["function_extent"].value("start_line", 0) != scope.value("start_line", -1) ||
                        item["function_extent"].value("start_column", 0) != scope.value("start_column", -1) ||
                        item["function_extent"].value("end_line", 0) != scope.value("end_line", -1) ||
                        item["function_extent"].value("end_column", 0) != scope.value("end_column", -1))) continue;
                declarations.push_back({{"kind", entry["observation"].value("semantic", false) ? "provider_signature_candidate" : "text_symbol_candidate"},
                    {"location", item}, {"evidence_ref", entry["id"]}});
            }
        }
        if (entry["tool"] != "repository.read" || collected_source) continue;
        collected_source = true;
        for (const auto & line : entry["observation"].value("lines", json::array())) {
            auto text = line.value("text", std::string{});
            const auto first = text.find_first_not_of(" \t");
            if (first == std::string::npos) continue;
            text.erase(0, first);
            for (const auto * marker : {"assert(", "assert (", "static_assert(", "static_assert (", "GGML_ASSERT(", "GGML_ASSERT ("})
                if (text.rfind(marker, 0) == 0) { expression(line, entry["id"], assertions, "assertion_text_candidate"); break; }
            if (text.rfind("//", 0) != 0 && (text.find("requires ") != std::string::npos || text.find("requires(") != std::string::npos))
                expression(line, entry["id"], language, "requires_clause_text_candidate");
            if ((text.rfind("if(", 0) == 0 || text.rfind("if (", 0) == 0) &&
                    (text.find("return") != std::string::npos || text.find("throw") != std::string::npos))
                expression(line, entry["id"], validation, "validation_guard_text_candidate");
        }
    }
    const auto documentation = brief.value("documentation", json::object());
    if (documentation.value("status", std::string{}) == "observed")
        for (const auto & line : documentation["observation"].value("lines", json::array())) {
            const auto text = line.value("text", std::string{});
            const auto start = text.find_first_not_of(" \t");
            if (start != std::string::npos && (text.compare(start, 2, "//") == 0 || text[start] == '*'))
                expression(line, documentation["evidence_ref"], docs, "adjacent_comment_candidate");
        }
    const auto tests = brief.value("test_candidates", json::object());
    const auto test_lines = [&](const json & location, const std::string & evidence) {
        if (!location.contains("context") || !location["context"].is_object()) return;
        for (const auto & line : location["context"].value("lines", json::array())) {
            const auto text = line.value("text", std::string{});
            const auto start = text.find_first_not_of(" \t");
            if (start != std::string::npos && (text.compare(start, 6, "assert") == 0 || text.compare(start, 5, "CHECK") == 0 || text.compare(start, 7, "require") == 0))
                expression(line, evidence, test_assertions, "test_assertion_text_candidate", location.value("path", std::string{}));
        }
    };
    if (tests.is_object()) {
        for (const auto & location : tests.value("matches", json::array())) test_lines(location, tests.value("evidence_ref", std::string{}));
        for (const auto & item : tests.value("semantic_reference_candidates", json::array()))
            if (item.contains("location")) test_lines(item["location"], item.value("evidence_ref", std::string{}));
    }
    brief["candidate_limit_reached"] = candidate_limit_reached;
    brief["test_assertion_candidates"] = std::move(test_assertions);
    for (const auto * category : {&declarations, &assertions, &validation, &language, &docs})
        for (const auto & item : *category) all.push_back(item);
    brief["schema"] = "code-contracts.v1";
    brief["contract_candidates"] = std::move(all);
    brief["declaration_candidates"] = std::move(declarations);
    brief["assertion_candidates"] = std::move(assertions);
    brief["language_constraint_candidates"] = std::move(language);
    brief["validation_candidates"] = std::move(validation);
    brief["documentation_candidates"] = std::move(docs);
    brief["documentation_status"] = documentation.value("status", std::string("unavailable"));
    brief.erase("documentation");
}
