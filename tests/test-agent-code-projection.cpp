#include "agent-clangd-projection.h"
#include "agent/tooling/adapters/families/code-contract-evidence.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {
using json = agent_clangd_json;
void require(bool value, const char * message) { if (!value) throw std::runtime_error(message); }
json range(int line, int column) {
    return {{"start", {{"line", line}, {"character", column}}},
        {"end", {{"line", line}, {"character", column + 3}}}};
}
}

int main() {
    const auto guards = [](const std::vector<std::string> & source, bool & limited) {
        common_adapter_json lines = common_adapter_json::array();
        for (size_t i = 0; i < source.size(); ++i) lines.push_back({{"line", i + 1}, {"text", source[i]}});
        return common_code_contract_guard_spans(lines, limited);
    };
    bool limited = false;
    auto spans = guards({"if (bad ||", "    missing) {", "  error = \"bad input\";", "  return false;", "}",
        "", "if (other)", "  throw failure();"}, limited);
    require(spans.size() == 2 && spans[0].first == 0 && spans[0].second == 4 && spans[1].first == 6 && spans[1].second == 7,
        "multiline and unbraced guard spans must preserve their source range without blank-line duplicates");
    spans = guards({"if (ready) { work(); }", "return false;", "// if (bad) return false;", "/*", "if (bad) return false;", "*/",
        "const char * example = R\"doc(", "if (bad) return false;", ")doc\";", "if (ready) { auto f = [] { return false; }; }", "if (ready) { while (poll()) return false; }"}, limited);
    require(spans.empty(), "sibling exits, comments, raw strings and nested lambda exits must not become parent guards");
    std::vector<std::string> long_guard = {"if (bad) {"};
    for (int i = 0; i < 20; ++i) long_guard.push_back("work();");
    long_guard.push_back("return false; }");
    spans = guards(long_guard, limited);
    require(spans.empty() && limited, "oversized guard scan must report its bound without crossing the window");
    common_adapter_json documented = {{"evidence", common_adapter_json::array()},
        {"documentation", {{"status", "observed"}, {"sources", common_adapter_json::array({{
            {"path", "fixture.h"}, {"basis", "clangd_declaration"}, {"evidence_ref", "e2"},
            {"observation", {{"lines", common_adapter_json::array({
                {{"line", 1}, {"text", "// Other overload."}}, {{"line", 2}, {"text", "int other();"}},
                {{"line", 3}, {"text", ""}}, {{"line", 4}, {"text", "/** Selected declaration."}},
                {{"line", 5}, {"text", "plain comment content"}}, {{"line", 6}, {"text", " */"}}})}}}}})}}}};
    common_code_contract_evidence(documented, {{"path", "fixture.cpp"}});
    require(documented["documentation_candidates"].size() == 3 && documented["documentation_candidates"][0]["source_line"]["line"] == 4,
        "declaration documentation must preserve the adjacent block without attaching the previous overload's comment");
    const auto root = std::filesystem::temp_directory_path() /
        ("llama-code-projection-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    try {
        std::filesystem::create_directories(root);
        std::filesystem::create_directories(root / "src");
        const auto utf8_name = std::filesystem::u8path("file \xc3\xa5#.cpp");
        const std::string utf8_relative = std::string("src/file ") + "\xc3\xa5" + "#.cpp";
        { std::ofstream source(root / "src" / utf8_name, std::ios::binary); source << "int target;\n"; }
        { std::ofstream source(root / "src" / "caller.cpp"); source << "int caller;\n"; }
        const auto selected = json{{"uri", agent_clangd_file_uri(root / "src" / utf8_name)},
            {"range", range(0, 0)}, {"selectionRange", range(3, 5)}, {"name", "target"}};
        const auto other = json{{"uri", agent_clangd_file_uri(root / "src" / "caller.cpp")},
            {"range", range(1, 0)}, {"selectionRange", range(2, 4)}, {"name", "caller"}};
        json projected;
        std::string error;
        require(agent_clangd_project_location(selected, root.string(), projected, error), "encoded source location must be accepted");
        if (!(projected["path"] == utf8_relative && projected["line"] == 4 && projected["column"] == 6)) {
            throw std::runtime_error("projection must decode the path and use the symbol selection range; got " + projected.dump());
        }
        require(agent_clangd_project_call({{"from", other}, {"fromRanges", json::array({range(8, 11)})}},
            selected, true, root.string(), projected, error), "raw incoming call must obtain its selected target");
        require(projected["from"]["name"] == "caller" && projected["to"]["name"] == "target" &&
            projected["call_sites"][0]["path"] == "src/caller.cpp" && projected["call_sites"][0]["line"] == 9,
            "incoming call direction and source anchors must be preserved");
        require(agent_clangd_project_call({{"to", other}, {"fromRanges", json::array({range(9, 2)})}},
            selected, false, root.string(), projected, error), "raw outgoing call must obtain its selected caller");
        require(projected["from"]["name"] == "target" && projected["to"]["name"] == "caller" &&
            projected["call_sites"][0]["path"] == utf8_relative, "outgoing call sites belong to the selected caller");
        auto invalid = selected;
        invalid["selectionRange"]["start"]["line"] = "3";
        require(!agent_clangd_project_location(invalid, root.string(), projected, error), "malformed coordinate must be rejected");
        invalid = selected;
        invalid["uri"] = agent_clangd_file_uri(root.parent_path() / "outside.cpp");
        require(!agent_clangd_project_location(invalid, root.string(), projected, error), "external source location must be rejected");
        for (const auto * uri : {"file://remote/src.cpp", "file:///tmp/%00.cpp", "file:///tmp/%zz.cpp"}) {
            invalid["uri"] = uri;
            require(!agent_clangd_project_location(invalid, root.string(), projected, error), "invalid local file URI must be rejected");
        }
        const auto linked = json{{"targetUri", selected["uri"]}, {"targetSelectionRange", range(5, 7)}};
        require(agent_clangd_project_location(linked, root.string(), projected, error) && projected["line"] == 6,
            "LocationLink must use its target selection range");
        require(!agent_clangd_project_call({{"from", other}, {"fromRanges", json::array()}}, selected, true,
            root.string(), projected, error), "missing call sites must not produce an evidenced relation");
        std::filesystem::remove_all(root);
        return 0;
    } catch (const std::exception & exception) {
        std::error_code ignored;
        std::filesystem::remove_all(root, ignored);
        std::fprintf(stderr, "%s\n", exception.what());
        return 1;
    }
}
