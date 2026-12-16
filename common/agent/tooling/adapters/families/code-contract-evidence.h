#pragma once

#include "agent/tooling/adapters/support/adapter-support.h"
#include <algorithm>
#include <cctype>

// Mask comments and literals without changing byte offsets. This is a bounded
// lexical view for source candidates, not an AST or a control-flow proof.
inline std::string common_code_contract_mask(std::string text) {
    enum class mode { code, block_comment, line_comment, quoted, raw } state = mode::code;
    char quote = 0;
    std::string raw_end;
    bool escaped = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char ch = text[i], next = i + 1 < text.size() ? text[i + 1] : '\0';
        if (state == mode::code) {
            if (ch == '/' && (next == '/' || next == '*')) {
                state = next == '/' ? mode::line_comment : mode::block_comment;
                text[i] = text[i + 1] = ' '; ++i;
            } else if (ch == 'R' && next == '"') {
                const auto open = text.find('(', i + 2);
                if (open != std::string::npos && open - i <= 18) {
                    raw_end = ")" + text.substr(i + 2, open - i - 2) + "\"";
                    std::fill(text.begin() + i, text.begin() + open + 1, ' '); i = open; state = mode::raw;
                }
            } else if (ch == '\'' || ch == '"') { state = mode::quoted; quote = ch; escaped = false; text[i] = ' '; }
        } else if (state == mode::raw) {
            if (text.compare(i, raw_end.size(), raw_end) == 0) {
                std::fill(text.begin() + i, text.begin() + i + raw_end.size(), ' '); i += raw_end.size() - 1; state = mode::code;
            } else if (ch != '\n') text[i] = ' ';
        } else if (state == mode::line_comment) {
            if (ch == '\n') state = mode::code; else text[i] = ' ';
        } else if (state == mode::block_comment) {
            if (ch == '*' && next == '/') { text[i] = text[i + 1] = ' '; ++i; state = mode::code; }
            else if (ch != '\n') text[i] = ' ';
        } else {
            if (ch != '\n') text[i] = ' ';
            if (!escaped && ch == quote) state = mode::code;
            if (!escaped && ch == '\\') escaped = true; else escaped = false;
        }
    }
    return text;
}

// Recognize bounded if-guard spans with direct return/throw statements. Nested
// blocks are left unclassified rather than attributing a nested exit to its parent.
inline std::vector<std::pair<size_t, size_t>> common_code_contract_guard_spans(
        const common_adapter_json & lines, bool & limited) {
    std::string text;
    std::vector<size_t> offsets;
    for (const auto & line : lines) { offsets.push_back(text.size()); text += line.value("text", std::string{}) + "\n"; }
    text = common_code_contract_mask(std::move(text));
    const auto word = [&](size_t at, const std::string & token) {
        if (text.compare(at, token.size(), token) != 0) return false;
        const auto after = at + token.size();
        return after == text.size() || (!std::isalnum(static_cast<unsigned char>(text[after])) && text[after] != '_');
    };
    std::vector<std::pair<size_t, size_t>> spans;
    for (size_t row = 0; row < offsets.size(); ++row) {
        const auto end_row = std::min(row + 16, offsets.size());
        const auto end = std::min(offsets[row] + 4096, end_row < offsets.size() ? offsets[end_row] : text.size());
        size_t at = offsets[row];
        const auto whitespace = [&] { while (at < end && std::isspace(static_cast<unsigned char>(text[at]))) ++at; };
        while (at < end && (text[at] == ' ' || text[at] == '\t' || text[at] == '\r')) ++at;
        if (at >= end || !word(at, "if")) continue;
        at += 2; whitespace();
        if (word(at, "constexpr")) { at += 9; whitespace(); }
        if (at >= end || text[at] != '(') continue;
        int parens = 0;
        do { if (text[at] == '(') ++parens; else if (text[at] == ')') --parens; ++at; } while (at < end && parens);
        if (parens) { limited = true; continue; }
        whitespace();
        bool exit = false, closed = false, nested = false;
        if (at < end && text[at] == '{') {
            int braces = 1; ++at;
            for (; at < end; ++at) {
                if (text[at] == '{') { ++braces; nested = true; }
                else if (text[at] == '}' && --braces == 0) { ++at; closed = true; break; }
                if (braces == 1 && (word(at, "if") || word(at, "for") || word(at, "while") || word(at, "switch") || word(at, "do") || word(at, "try"))) nested = true;
                if (braces == 1 && (at == 0 || (!std::isalnum(static_cast<unsigned char>(text[at - 1])) && text[at - 1] != '_')) &&
                        (word(at, "return") || word(at, "throw"))) exit = true;
            }
        } else if (at < end && (word(at, "return") || word(at, "throw"))) {
            exit = true;
            for (; at < end; ++at) { if (text[at] == '{') nested = true; if (text[at] == ';') { ++at; closed = true; break; } }
        } else continue;
        if (!closed) { limited = true; continue; }
        if (!exit || nested) continue;
        const auto last = std::upper_bound(offsets.begin(), offsets.end(), at - 1) - offsets.begin() - 1;
        spans.push_back({row, static_cast<size_t>(last)});
    }
    return spans;
}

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
    json validation_scan = nullptr;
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

        }
        const auto lines = entry["observation"].value("lines", json::array());
        bool limited = false;
        for (const auto & span : common_code_contract_guard_spans(lines, limited)) {
            expression(lines[span.first], entry["id"], validation, "validation_guard_text_candidate");
            if (validation.empty() || candidate_limit_reached) break;
            validation.back()["source_range"] = {{"start_line", lines[span.first]["line"]}, {"end_line", lines[span.second]["line"]}};
            validation.back()["source_lines"] = json::array();
            for (size_t i = span.first; i <= span.second; ++i) validation.back()["source_lines"].push_back(lines[i]);
        }
        validation_scan = {{"method", "bounded_lexical_guards"}, {"complete", false}, {"limit_reached", limited}, {"max_guard_lines", 16}, {"max_guard_bytes", 4096}};
    }
    // Adding an ordered_json key can invalidate the evidence iterators.
    if (!validation_scan.is_null()) brief["validation_scan"] = std::move(validation_scan);
    const auto documentation = brief.value("documentation", json::object());
    json documentation_sources = documentation.value("sources", json::array());
    if (documentation_sources.empty() && documentation.contains("observation")) documentation_sources.push_back({
        {"path", path}, {"basis", "implementation_adjacent"}, {"observation", documentation["observation"]}, {"evidence_ref", documentation["evidence_ref"]}});
    brief["documentation_sources"] = json::array();
    for (const auto & source : documentation_sources) {
        brief["documentation_sources"].push_back({{"path", source["path"]}, {"basis", source["basis"]}, {"evidence_ref", source["evidence_ref"]},
            {"complete", source["observation"].value("complete", false)}});
        const auto lines = source["observation"].value("lines", json::array());
        std::vector<size_t> adjacent;
        bool block = false;
        for (size_t i = lines.size(); i > 0; --i) {
            const auto text = lines[i - 1].value("text", std::string{});
            const auto start = text.find_first_not_of(" \t\r");
            if (start == std::string::npos) continue;
            const auto clean = text.substr(start);
            const bool closes = clean.find("*/") != std::string::npos;
            if (!block && !closes && clean.rfind("//", 0) != 0 && clean.rfind("/*", 0) != 0) break;
            adjacent.push_back(i - 1);
            if (closes) block = true;
            if (clean.find("/*") != std::string::npos) block = false;
        }
        std::reverse(adjacent.begin(), adjacent.end());
        for (const auto i : adjacent) {
            if (docs.size() >= 64) { candidate_limit_reached = true; break; }
            expression(lines[i], source["evidence_ref"], docs, "adjacent_comment_candidate", source["path"]);
            docs.back()["basis"] = source["basis"];
        }
    }
    brief["documentation_declaration_status"] = documentation.value("declaration_status", std::string("not_requested"));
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
