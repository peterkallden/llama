#pragma once

#include "agent-lsp-protocol.h"

#include <filesystem>
#include <cstdint>

// LSP wire data is normalized here before entering the code tool contract.
// Only local file locations within the host repository are exposed.
bool agent_lsp_repository_path(const std::string & repository_root, const std::filesystem::path & input,
    std::filesystem::path & output, std::string & error);
bool agent_lsp_project_location(const agent_lsp_json & input,
    const std::string & repository_root, agent_lsp_json & output, std::string & error);
bool agent_lsp_project_call(const agent_lsp_json & input,
    const agent_lsp_json & selected, bool incoming, const std::string & repository_root,
    agent_lsp_json & output, std::string & error);

// DocumentSymbol ranges are provider-reported semantic scopes, not text guesses.
agent_lsp_json agent_lsp_enclosing_function(const agent_lsp_json & symbols,
    int64_t line, int64_t column, const std::string & uri, const std::string & repository_root,
    const std::string & backend = "lsp");
