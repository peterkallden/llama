#include "agent-code-provider-bindings.h"
#include "../code/agent-csharp-project.h"

bool agent_code_backend_enabled(const std::string & backend) {
#ifdef LLAMA_AGENT_TOOLS_USE_CLANG
    if (backend == "clangd") return true;
#endif
    return backend == "rust-analyzer" || backend == "csharp-ls";
}

// A null profile denotes the historical, explicit clangd-only host setting.
// Scoped profiles select a server and approved manifest through the registry.
agent_lsp_session_config agent_code_provider_config(const agent_host_diagnostics_config & diagnostics,
        const std::string & root, const agent_lsp_json & profile, const std::string & metadata_cache,
        const std::shared_ptr<agent_project_file_watch_service> & watcher) {
    agent_lsp_session_config config;
    config.repository_root = root;
    config.request_timeout_ms = diagnostics.semantic_request_timeout_ms;
    config.file_watch_service = watcher;
    config.backend = profile.is_null() ? "clangd" : profile.value("server", std::string("clangd"));
    config.strict_capabilities = !profile.is_null();
    if (config.backend == "clangd") {
        config.executable = diagnostics.clangd_executable;
        config.compile_commands_dir = profile.is_null() ? diagnostics.compile_commands : metadata_cache;
        config.compile_commands_source = profile.is_null() ? diagnostics.compile_commands_source : profile.at("compile_commands").get<std::string>();
        config.compile_commands_destination = profile.is_null() ? diagnostics.compile_commands_destination : metadata_cache;
    } else if (config.backend == "rust-analyzer") {
        config.executable = diagnostics.rust_analyzer_executable;
        const agent_lsp_json settings = {{"linkedProjects", agent_lsp_json::array({profile.at("project_file")})},
            {"cargo", {{"buildScripts", {{"enable", false}}}}}, {"procMacro", {{"enable", false}}}, {"checkOnSave", false}};
        config.initialization_options = settings;
        config.workspace_configuration = {{"rust-analyzer", settings}};
    } else if (config.backend == "csharp-ls") {
        config.executable = diagnostics.csharp_ls_executable;
        config.arguments = {"--solution", agent_csharp_solution(profile.at("project_file").get<std::string>(),
            std::filesystem::path(metadata_cache).parent_path())};
        config.workspace_configuration = {{"csharp", {{"analyzersEnabled", false}, {"useMetadataUris", false}}}};
    } else throw std::runtime_error("Unsupported analysis server.");
    return config;
}

std::shared_ptr<agent_lsp_code_provider> agent_make_legacy_code_provider(
        const agent_host_diagnostics_config & diagnostics, const std::string & root,
        const std::shared_ptr<agent_project_file_watch_service> & watcher) {
    if (diagnostics.semantic_backend != "clangd" || root.empty() || !agent_code_backend_enabled("clangd")) return {};
    return agent_make_code_provider(agent_code_provider_config(diagnostics, root, nullptr, {}, watcher));
}

// Use after source resolution. No server-specific callbacks escape into tools.
void agent_bind_code_provider(common_native_tool_bindings & bindings,
        const std::shared_ptr<agent_lsp_code_provider> & provider, const std::string & compilation_database) {
    if (!provider) return;
    bindings.code_compile_commands = compilation_database;
    bindings.code_status = [provider]() { return common_tool_execution_result::success(provider->status_snapshot().dump()); };
    bindings.code_refresh = [provider]() { return provider->refresh(); };
    bindings.code_symbols = [provider](const std::string & input) { return provider->symbol(input); };
    bindings.code_references = [provider](const std::string & input) { return provider->references(input); };
    bindings.code_calls = [provider](const std::string & input) { return provider->call_hierarchy(input); };
    bindings.code_syntax = [provider](const std::string & input) { return provider->syntax(input); };
    bindings.diagnostics_symbol = bindings.code_symbols;
    bindings.diagnostics_references = bindings.code_references;
    bindings.diagnostics_call_hierarchy = bindings.code_calls;
}
