#include "agent-code-syntax.h"
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <vector>
#ifdef LLAMA_AGENT_CODE_SYNTAX
#include <tree_sitter/api.h>
extern "C" const TSLanguage * tree_sitter_cpp();
extern "C" const TSLanguage * tree_sitter_rust();
extern "C" const TSLanguage * tree_sitter_c_sharp();
namespace {
using json = agent_lsp_json;
bool function_node(TSNode node) {
    const std::string type = ts_node_type(node);
    return type == "function_definition" || type == "function_item" || type == "method_declaration" || type == "constructor_declaration" || type == "local_function_statement" || type == "lambda_expression" || type == "closure_expression" || type == "anonymous_method_expression";
}
std::string text_of(TSNode node, const std::string & text) {
    // Optional name fields are absent for anonymous and some C++ declarators.
    if (ts_node_is_null(node)) return {};
    const auto first = ts_node_start_byte(node), last = ts_node_end_byte(node);
    return last <= text.size() && last >= first ? text.substr(first, last - first) : std::string{};
}
json range_of(TSNode node, const std::string & text) {
    const auto first = ts_node_start_point(node), last = ts_node_end_point(node);
    const auto utf16_column = [&](TSPoint point, uint32_t byte) {
        uint32_t units = 0;
        for (size_t i = byte - point.column; i < byte && i < text.size(); ++i) {
            const auto c = static_cast<unsigned char>(text[i]);
            if ((c & 0xc0) != 0x80) units += c >= 0xf0 ? 2 : 1;
        }
        return units + 1;
    };
    return {{"start_line", first.row + 1}, {"start_column", utf16_column(first, ts_node_start_byte(node))},
        {"end_line", last.row + 1}, {"end_column", utf16_column(last, ts_node_end_byte(node))}, {"end_exclusive", true}, {"column_encoding", "utf-16"}};
}
}
#endif
agent_lsp_json agent_code_syntax(const std::string & path, const std::string & text, const std::string & symbol, int64_t line, int64_t column) {
    using json = agent_lsp_json;
    json result = {{"backend", "tree-sitter"}, {"status", "unavailable"}, {"complete", false}, {"establishes_invariants", false},
        {"assertion_candidates", json::array()}, {"validation_candidates", json::array()}};
#ifdef LLAMA_AGENT_CODE_SYNTAX
    if (text.size() > 4 * 1024 * 1024 || line < 0 || column < 0 || (column && !line)) { result["reason"] = "input_limit"; return result; }
    const auto ext = std::filesystem::path(path).extension().string();
    const auto language = ext == ".rs" ? tree_sitter_rust() : ext == ".cs" ? tree_sitter_c_sharp() :
        (ext == ".cpp" || ext == ".cc" || ext == ".cxx" || ext == ".h" || ext == ".hpp") ? tree_sitter_cpp() : nullptr;
    if (!language) { result["reason"] = "unsupported_language"; return result; }
    TSParser * parser = ts_parser_new();
    if (!parser) { result["reason"] = "parser_unavailable"; return result; }
    if (!ts_parser_set_language(parser, language)) { ts_parser_delete(parser); result["reason"] = "grammar_abi_mismatch"; return result; }
    ts_parser_set_timeout_micros(parser, 200000);
    TSTree * tree = ts_parser_parse_string(parser, nullptr, text.data(), static_cast<uint32_t>(text.size()));
    if (!tree) { ts_parser_delete(parser); result["reason"] = "parse_budget"; return result; }
    auto root = ts_tree_root_node(tree);
    TSNode selected{};
    bool ambiguous = false;
    std::vector<TSNode> pending{root};
    size_t visited = 0;
    while (!pending.empty() && visited++ < 100000) {
        const auto node = pending.back(); pending.pop_back();
        const auto first = ts_node_start_point(node).row + 1, last = ts_node_end_point(node).row + 1;
        if (line && (line < first || line > last)) continue;
        if (function_node(node)) {
            auto name = ts_node_child_by_field_name(node, "name", 4);
            auto declaration = ts_node_child_by_field_name(node, "declarator", 10);
            for (int i = 0; ts_node_is_null(name) && !ts_node_is_null(declaration) && i < 8; ++i) {
                const std::string type = ts_node_type(declaration);
                if (type == "identifier" || type == "field_identifier" || type == "destructor_name" || type == "operator_name") { name = declaration; break; }
                if (type == "qualified_identifier") {
                    declaration = ts_node_child_by_field_name(declaration, "name", 4);
                    continue;
                }
                declaration = ts_node_child_by_field_name(declaration, "declarator", 10);
            }
            if ((symbol.empty() && line) || (!symbol.empty() && text_of(name, text) == symbol)) {
                const auto extent = range_of(node, text);
                const auto point = std::make_pair(line, column);
                const auto position_first = std::make_pair(extent["start_line"].get<int64_t>(), extent["start_column"].get<int64_t>());
                const auto position_last = std::make_pair(extent["end_line"].get<int64_t>(), extent["end_column"].get<int64_t>());
                if (!column || (point >= position_first && point < position_last)) {
                    if (ts_node_is_null(selected)) selected = node;
                    else ambiguous = true;
                }
            }
        }
        for (uint32_t i = 0; i < ts_node_named_child_count(node); ++i) pending.push_back(ts_node_named_child(node, i));
    }
    const bool search_limited = !pending.empty();
    if (search_limited) result["limit_reached"] = true;
    result["parse_has_errors"] = ts_node_has_error(root);
    if (!ts_node_is_null(selected) && !ambiguous) {
        result["status"] = "available";
        result["function_extent"] = range_of(selected, text);
        pending = {selected}; visited = 0; size_t retained_bytes = 0;
        while (!pending.empty() && visited++ < 100000) {
            const auto node = pending.back(); pending.pop_back();
            if (!ts_node_eq(node, selected) && function_node(node)) continue;
            const std::string type = ts_node_type(node);
            const auto value = text_of(node, text);
            const bool assertion = (type == "call_expression" || type == "invocation_expression" || type == "macro_invocation") &&
                (value.rfind("assert(", 0) == 0 || value.rfind("assert!(", 0) == 0 || value.rfind("assert_eq!(", 0) == 0 ||
                 value.rfind("debug_assert!(", 0) == 0 || value.rfind("Debug.Assert(", 0) == 0 || value.rfind("System.Diagnostics.Debug.Assert(", 0) == 0 || value.rfind("GGML_ASSERT(", 0) == 0);
            const bool guard = type == "if_expression" || type == "if_statement";
            bool exit = false, nested = false;
            if (guard) {
                auto body = ts_node_child_by_field_name(node, "consequence", 11);
                std::vector<TSNode> children;
                if (!ts_node_is_null(body)) children.push_back(body);
                size_t count = 0;
                while (!children.empty() && count++ < 256) {
                    const auto child = children.back(); children.pop_back();
                    const std::string kind = ts_node_type(child);
                    if (kind == "return_expression" || kind == "return_statement" || kind == "throw_statement" || kind == "throw_expression") exit = true;
                    if (function_node(child) || kind == "if_expression" || kind == "if_statement" || kind.find("loop") != std::string::npos || kind.find("while") != std::string::npos || kind.find("for_") == 0 || kind == "lambda_expression" || kind == "closure_expression") { nested = true; continue; }
                    for (uint32_t i = 0; i < ts_node_named_child_count(child); ++i) children.push_back(ts_node_named_child(child, i));
                }
                if (count >= 256) nested = true;
            }
            if (assertion || (guard && exit && !nested)) {
                auto & output = result[assertion ? "assertion_candidates" : "validation_candidates"];
                const auto point = ts_node_start_point(node);
                const auto line_start = ts_node_start_byte(node) - point.column;
                const auto line_end = text.find('\n', line_start);
                const auto first_line = text.substr(line_start, std::min<size_t>(512, (line_end == std::string::npos ? text.size() : line_end) - line_start));
                const auto retained = value.size() + first_line.size();
                if (output.size() < 64 && value.size() <= 4096 && retained <= 4096 - retained_bytes) { retained_bytes += retained; output.push_back({{"kind", assertion ? "assertion_syntax_candidate" : "validation_guard_syntax_candidate"},
                    {"path", path}, {"source_line", {{"line", point.row + 1}, {"text", first_line}, {"truncated", (line_end == std::string::npos ? text.size() : line_end) - line_start > 512}}}, {"source_range", range_of(node, text)}, {"text", value}, {"interpretation", "Syntax candidate; runtime reachability and behavioral invariants are not established."}}); }
                else result["limit_reached"] = true;
            }
            for (uint32_t i = 0; i < ts_node_named_child_count(node); ++i) pending.push_back(ts_node_named_child(node, i));
        }
        if (!pending.empty()) result["limit_reached"] = true;
    } else result["reason"] = ambiguous ? "ambiguous_function" : search_limited ? "traversal_budget" : "function_not_found";
    for (const auto * category : {"assertion_candidates", "validation_candidates"})
        std::sort(result[category].begin(), result[category].end(), [](const json & left, const json & right) {
            return std::make_pair(left["source_range"]["start_line"].get<uint32_t>(), left["source_range"]["start_column"].get<uint32_t>()) <
                std::make_pair(right["source_range"]["start_line"].get<uint32_t>(), right["source_range"]["start_column"].get<uint32_t>());
        });
    ts_tree_delete(tree); ts_parser_delete(parser);
#else
    (void) path; (void) text; (void) symbol; (void) line; (void) column;
    result["reason"] = "syntax_support_not_built";
#endif
    return result;
}
