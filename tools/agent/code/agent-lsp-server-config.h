#pragma once
// Language-specific launch defaults. The session only transports LSP messages.
#include "agent-lsp-session.h"
inline agent_lsp_session_config agent_lsp_prepare_server_config(agent_lsp_session_config config) {
    if (config.backend == "clangd" && config.arguments.empty()) {
        config.arguments.push_back("--offset-encoding=utf-16");
        if (!config.compile_commands_dir.empty() && config.compile_commands_dir != "auto")
            config.arguments.push_back("--compile-commands-dir=" + config.compile_commands_dir);
    }
    return config;
}
