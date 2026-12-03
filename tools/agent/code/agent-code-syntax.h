#pragma once
// Bounded syntax observations only. These do not prove invariants or resolve calls.
#include "agent-lsp-protocol.h"
agent_lsp_json agent_code_syntax(const std::string & path, const std::string & text,
    const std::string & symbol, int64_t line, int64_t column = 0);
