#include "tools/agent/code/agent-lsp-provider.h"
#include "tools/agent/code/agent-code-syntax.h"
#include "tools/agent/code/agent-csharp-project.h"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
namespace {
using json = agent_lsp_json;
void require(bool value, const std::string & message) { if (!value) throw std::runtime_error(message); }
}
int run(int argc, char ** argv) {
    if (argc != 3) { std::cout << "language server unavailable; skipped\n"; return 77; }
    namespace fs = std::filesystem;
    const std::string backend = argv[1];
    const auto root = fs::temp_directory_path() / ("llama-language-smoke-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    struct cleanup { fs::path root; ~cleanup() { std::error_code ec; fs::remove_all(root, ec); } } cleanup{root};
    const bool rust = backend == "rust-analyzer";
    if (rust) {
        std::ofstream(root / "Cargo.toml") << "[package]\nname = \"analysis_fixture\"\nversion = \"0.1.0\"\nedition = \"2021\"\n[lib]\npath = \"lib.rs\"\n";
        std::ofstream(root / "lib.rs") << "mod caller;\npub fn lookup(value: i32) -> i32 {\n    assert!(value > 0);\n    if value < 0 { return 0; }\n    value\n}\n";
        std::ofstream(root / "caller.rs") << "pub fn first() -> i32 { crate::lookup(1) }\n";
    } else {
        std::ofstream(root / "Fixture.csproj") << "<Project Sdk=\"Microsoft.NET.Sdk\"><PropertyGroup><TargetFramework>net10.0</TargetFramework></PropertyGroup></Project>\n";
        std::ofstream(root / "Lookup.cs") << "public static class Store {\n    public static int Lookup(int value) {\n        System.Diagnostics.Debug.Assert(value > 0);\n        if (value < 0) { return 0; }\n        return value;\n    }\n}\n";
        std::ofstream(root / "Caller.cs") << "public static class Caller { public static int First() { return Store.Lookup(1); } }\n";
    }
    agent_lsp_session_config config{argv[2], root.string(), "", 30000, 1000};
    config.backend = backend; config.strict_capabilities = true;
    if (rust) {
        config.initialization_options = {{"linkedProjects", json::array({(root / "Cargo.toml").string()})},
            {"cargo", {{"buildScripts", {{"enable", false}}}}}, {"procMacro", {{"enable", false}}}, {"checkOnSave", false}};
        config.workspace_configuration = {{"rust-analyzer", config.initialization_options}};
    } else config.arguments = {"--solution", agent_csharp_solution((root / "Fixture.csproj").string(), root / "host-cache")};
    auto provider = agent_make_code_provider(config);
    const auto path = rust ? "lib.rs" : "Lookup.cs";
    const auto symbol = rust ? "lookup" : "Lookup";
    const auto column = rust ? 8 : 23;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    bool found = false;
    do {
        const auto response = provider->references(json{{"symbol", symbol}, {"definition_path", path}, {"definition_line", 2}, {"definition_column", column}, {"include_context", true}}.dump());
        if (!response.ok && response.failure_code == "tool.code.changes_pending") { require(provider->refresh().ok, "reconciliation failed"); continue; }
        if (!response.ok) throw std::runtime_error(response.safe_summary + " " + response.output);
        const auto result = json::parse(response.output);
        for (const auto & item : result["results"]) if (item["path"] == (rust ? "caller.rs" : "Caller.cs")) {
            found = true;
            require(item["enclosing_function"]["function_extent"]["provider"] == backend + ".documentSymbol", "wrong caller scope provenance");
        }
        if (found) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    } while (std::chrono::steady_clock::now() < deadline);
    require(found, "cross-file reference not found: " + backend + " " + provider->status_snapshot().dump());
    const auto symbols = provider->symbol(json{{"symbol", symbol}, {"path_hint", path}}.dump());
    require(symbols.ok && !json::parse(symbols.output)["definitions"].empty(), "semantic symbol not found");
    const auto symbol_result = json::parse(symbols.output);
    require(symbol_result["definitions"][0]["function_extent"]["provider"] == backend + ".documentSymbol", "wrong symbol scope provenance");
    const auto calls = provider->call_hierarchy(json{{"symbol", symbol}, {"path_hint", path}, {"line", 2}, {"column", column}}.dump());
    require(calls.ok || calls.failure_code == "tool.code.unsupported_feature", "unexpected call hierarchy failure");
    if (calls.ok) {
        bool caller_found = false;
        const auto call_result = json::parse(calls.output);
        for (const auto & edge : call_result["callers"])
            if (edge["from"]["path"] == (rust ? "caller.rs" : "Caller.cs")) caller_found = true;
        require(caller_found, "supported call hierarchy omitted the known cross-file caller: " + calls.output);
    }
    const auto syntax = provider->syntax(json{{"path", path}, {"symbol", symbol}, {"line", 2}}.dump());
    require(syntax.ok, "syntax request failed");
    const auto parsed = json::parse(syntax.output);
    if (parsed.value("status", std::string{}) == "available") {
        require(parsed["validation_candidates"].size() == 1, "expected one function-scoped syntax guard");
        require(parsed["assertion_candidates"].size() == 1, "expected one syntax assertion");
    }
    std::cout << "backend=" << backend << " cross_file_reference=true symbol=true calls=" << (calls.ok ? "supported" : "unsupported")
        << " syntax=" << parsed["status"] << "\n";
    require(provider->refresh().ok, "refresh failed");
    return 0;
}

int main(int argc, char ** argv) {
    try { return run(argc, argv); }
    catch (const std::exception & error) { std::cerr << error.what() << "\n"; return 1; }
}
