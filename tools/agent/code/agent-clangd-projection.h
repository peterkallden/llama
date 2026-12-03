#pragma once
#include "agent-clangd-protocol.h"
// Compatibility facade. New integrations use the shared LSP implementation.
#include "agent-lsp-projection.h"
inline constexpr auto agent_clangd_repository_path = agent_lsp_repository_path;
inline constexpr auto agent_clangd_project_location = agent_lsp_project_location;
inline constexpr auto agent_clangd_project_call = agent_lsp_project_call;
inline agent_clangd_json agent_clangd_enclosing_function(const agent_clangd_json & symbols,
        int64_t line, int64_t column, const std::string & uri, const std::string & root) {
    return agent_lsp_enclosing_function(symbols, line, column, uri, root, "clangd");
}
