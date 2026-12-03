#pragma once
// Host-owned construction/binding seams shared by project, CLI, daemon and MCP.
// Callers authorize roots/profiles first. Preparation may write the private
// project cache, never source definitions. Executables come from host settings;
// this layer never grants source access or starts plans/builds/inference.
#include "agent-diagnostics-config.h"
#include "../code/agent-lsp-provider.h"
#include "agent/tooling/adapters/adapter-bindings.h"

bool agent_code_backend_enabled(const std::string & backend);
agent_lsp_session_config agent_code_provider_config(const agent_host_diagnostics_config & diagnostics,
    const std::string & root, const agent_lsp_json & profile, const std::string & metadata_cache,
    const std::shared_ptr<agent_project_file_watch_service> & watcher = {});
std::shared_ptr<agent_lsp_code_provider> agent_make_legacy_code_provider(
    const agent_host_diagnostics_config & diagnostics, const std::string & root,
    const std::shared_ptr<agent_project_file_watch_service> & watcher = {});
void agent_bind_code_provider(common_native_tool_bindings & bindings,
    const std::shared_ptr<agent_lsp_code_provider> & provider, const std::string & compilation_database = {});
