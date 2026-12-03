#pragma once
// Compatibility facade. New integrations use the shared LSP implementation.
#include "agent-lsp-protocol.h"
using agent_clangd_json = agent_lsp_json;
using agent_clangd_message_decoder = agent_lsp_message_decoder;
inline constexpr auto agent_clangd_encode_message = agent_lsp_encode_message;
inline agent_clangd_json agent_clangd_request(int64_t id, const std::string & method, const agent_clangd_json & params = agent_clangd_json::object()) { return agent_lsp_request(id, method, params); }
inline agent_clangd_json agent_clangd_notification(const std::string & method, const agent_clangd_json & params = agent_clangd_json::object()) { return agent_lsp_notification(method, params); }
inline constexpr auto agent_clangd_file_uri = agent_lsp_file_uri;
