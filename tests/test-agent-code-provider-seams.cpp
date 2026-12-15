// Contract checks for host construction/binding and server project adapters.
// No language server or model is launched; real-server behavior has smoke tests.
#include "tools/agent/host/agent-code-provider-bindings.h"
#include "tools/agent/code/agent-clangd-projection.h"
#include "tools/agent/code/agent-lsp-server-config.h"
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using json = agent_lsp_json;
void require(bool condition, const char * message) { if (!condition) throw std::runtime_error(message); }
}
int main() {
    try {
        namespace fs = std::filesystem;
        const auto root = fs::temp_directory_path() / ("code-provider-seams-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(root);
        struct cleanup { fs::path root; ~cleanup() { std::error_code ec; fs::remove_all(root, ec); } } cleanup{root};
        std::ofstream(root / "source.cpp") << "int fixture() { return 1; }\n";
        std::ofstream(root / "Cargo.toml") << "[package]\nname=\"fixture\"\nversion=\"0.1.0\"\n";
        std::ofstream(root / "Fixture.csproj") << "<Project Sdk=\"Microsoft.NET.Sdk\" />";
        const auto database = root / "input.json";
        std::ofstream(database) << json::array({{{"directory", root.string()}, {"file", "source.cpp"}, {"arguments", {"c++", "-c", "source.cpp"}}}}).dump();
        agent_host_diagnostics_config diagnostics;
        diagnostics.clangd_executable = "host-clangd";
        diagnostics.rust_analyzer_executable = "host-rust";
        diagnostics.csharp_ls_executable = "host-csharp";
        diagnostics.semantic_request_timeout_ms = 1234;
        diagnostics.compile_commands = database.string();
        auto watcher = std::make_shared<agent_project_file_watch_service>();
        require(agent_code_backend_enabled("rust-analyzer") && agent_code_backend_enabled("csharp-ls"), "non-Clang servers disabled");
        require(!agent_code_backend_enabled("unknown"), "unknown server enabled");
#ifdef EXPECT_CLANG_BACKEND
        require(agent_code_backend_enabled("clangd"), "Clang support unexpectedly disabled");
#else
        require(!agent_code_backend_enabled("clangd"), "Clang support unexpectedly enabled");
#endif
        require(!agent_make_legacy_code_provider(diagnostics, root.string(), watcher), "auto setting activated legacy provider");
        diagnostics.semantic_backend = "clangd";
        const auto legacy = agent_code_provider_config(diagnostics, root.string(), nullptr, {}, watcher);
        require(legacy.executable == "host-clangd" && !legacy.strict_capabilities && legacy.file_watch_service == watcher, "legacy host settings changed");
        auto provider = agent_make_legacy_code_provider(diagnostics, root.string(), watcher);
        require(bool(provider) == agent_code_backend_enabled("clangd"), "legacy feature gate bypassed");
        require(!agent_make_legacy_code_provider(diagnostics, {}, watcher), "empty legacy root accepted");
        const auto cache = root / "cache/compile_commands.json";
        fs::create_directories(cache.parent_path());
        const auto clang = agent_code_provider_config(diagnostics, root.string(), {{"compile_commands", database.string()}}, cache.string(), watcher);
        agent_lsp_project clang_project(clang);
        bool changed = false; std::string error;
        require(clang_project.update_metadata(changed, error) && changed, "database publication failed");
        require(clang_project.has_valid_cached_metadata(), "published database invalid");
        const auto seed = clang_project.index_seed();
        require(seed && fs::equivalent(seed->path, root / "source.cpp") && seed->language == "cpp", "authorized index seed missing");
#ifdef _WIN32
        auto alternate_drive = seed->path.generic_string();
        if (alternate_drive.size() > 2 && alternate_drive[1] == ':') {
            alternate_drive[0] = alternate_drive[0] >= 'a' && alternate_drive[0] <= 'z'
                ? char(alternate_drive[0] - 'a' + 'A') : char(alternate_drive[0] - 'A' + 'a');
            fs::path resolved;
            require(agent_lsp_repository_path(root.string(), alternate_drive, resolved, error) &&
                fs::equivalent(resolved, seed->path), "drive spelling changed repository authority");
        }
#endif
        const auto launch = agent_lsp_prepare_server_config(clang_project.config());
        require(launch.arguments.size() == 2, "Clang launch flags missing");
        require(clang_project.metadata_changed({agent_project_file_change_kind::changed, database.string()}), "database change missed");
        require(clang_project.invalidates_metadata({agent_project_file_change_kind::changed, (root / "CMakeLists.txt").string()}), "build metadata change missed");
        for (const auto & backend : {std::string("rust-analyzer"), std::string("csharp-ls")}) {
            const auto manifest = root / (backend == "rust-analyzer" ? "Cargo.toml" : "Fixture.csproj");
            auto config = agent_code_provider_config(diagnostics, root.string(),
                {{"server", backend}, {"project_file", manifest.string()}, {"executable", "untrusted-executable"}}, cache.string(), watcher);
            require(config.executable == (backend == "rust-analyzer" ? "host-rust" : "host-csharp"), "profile overrode host executable");
            require(config.request_timeout_ms == 1234 && config.strict_capabilities, "scoped launch settings lost");
            if (backend == "rust-analyzer") {
                require(config.initialization_options["cargo"]["buildScripts"]["enable"] == false, "Rust build scripts enabled");
                require(config.initialization_options["procMacro"]["enable"] == false, "Rust procedural macros enabled");
            } else require(fs::path(config.arguments.at(1)).extension() == ".sln", "C# project not adapted");
            config.compile_commands_dir = "/missing/database";
            config.compile_commands_source = "/missing/database.json";
            agent_lsp_project project(config);
            require(project.config().compile_commands_dir.empty() && project.config().compile_commands_source.empty(), "Clang fields leaked into non-Clang project");
            require(project.update_metadata(changed, error) && !changed && !project.index_seed(), "non-Clang adapter touched database");
            require(project.requires_restart({agent_project_file_change_kind::changed, manifest.string()}), "manifest refresh missed");
            require(!project.invalidates_metadata({agent_project_file_change_kind::changed, "CMakeLists.txt"}), "Clang staleness leaked into another server");
            const auto extensions = project.watch_config().file_extensions;
            require(std::find(extensions.begin(), extensions.end(), ".cpp") == extensions.end(), "C++ watcher leaked into another server");
            const auto selected = agent_make_code_provider(config);
            common_native_tool_bindings bindings;
            agent_bind_code_provider(bindings, selected);
            require(bindings.code_symbols && bindings.code_references && bindings.code_calls && bindings.code_syntax && bindings.diagnostics_symbol, "incomplete tool binding");
            require(bindings.code_compile_commands.empty(), "database leaked into generic tool binding");
            const auto status = bindings.code_status();
            require(status.ok && json::parse(status.output)["backend"] == backend, "binding selected wrong provider");
            json symbols = json::array({{{"name", "fixture"}, {"kind", 12}, {"range", {{"start", {{"line", 0}, {"character", 0}}}, {"end", {{"line", 0}, {"character", 27}}}}}}});
            symbols[0]["selectionRange"] = {{"start", {{"line", 0}, {"character", 4}}}, {"end", {{"line", 0}, {"character", 11}}}};
            const auto uri = agent_lsp_file_uri(root / "source.cpp");
            const auto scope = agent_lsp_enclosing_function(symbols, 0, 5, uri, root.string(), backend);
            require(scope["function_extent"]["provider"] == backend + ".documentSymbol", "incorrect server provenance");
            const auto alias_uri = uri.substr(0, uri.find_last_of('/') + 1) + "./source.cpp";
            const auto alias_scope = agent_lsp_enclosing_function(symbols, 0, 5, alias_uri, root.string(), backend);
            require(!alias_scope.is_null() && alias_scope["function_extent"]["provider"] == backend + ".documentSymbol",
                "equivalent URI spelling lost function scope");
            require(agent_lsp_file_uri(root / "." / "source.cpp") == uri, "file URI is not canonical");
            const auto compatible = agent_clangd_enclosing_function(symbols, 0, 5, uri, root.string());
            require(compatible["function_extent"]["provider"] == "clangd.documentSymbol", "legacy provenance changed");
        }
        bool rejected = false;
        try { agent_code_provider_config(diagnostics, root.string(), {{"server", "unknown"}}, cache.string()); }
        catch (const std::exception &) { rejected = true; }
        require(rejected, "unknown server accepted");
        std::cout << "shared construction/binding, project adapters and provenance passed\n";
        return 0;
    } catch (const std::exception & error) { std::cerr << error.what() << '\n'; return 1; }
}
