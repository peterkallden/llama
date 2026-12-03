#pragma once
#include "agent-clangd-protocol.h"
// Compatibility facade. New integrations use the shared LSP implementation.
#include "agent-lsp-projection.h"
inline constexpr auto agent_clangd_repository_path = agent_lsp_repository_path;
inline constexpr auto agent_clangd_project_location = agent_lsp_project_location;
inline constexpr auto agent_clangd_project_call = agent_lsp_project_call;
inline constexpr auto agent_clangd_enclosing_function = agent_lsp_enclosing_function;
