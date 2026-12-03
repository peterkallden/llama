#pragma once
#include "agent-clangd-protocol.h"
// Compatibility facade. New integrations use the shared LSP implementation.
#include "agent-lsp-session.h"
using agent_clangd_session_config = agent_lsp_session_config;
using agent_clangd_session = agent_lsp_session;
