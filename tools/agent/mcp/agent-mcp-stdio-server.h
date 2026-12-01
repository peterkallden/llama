#pragma once

#include "agent-mcp-server-tool-registry.h"
#include "agent-mcp-server-protocol.h"

#include <functional>
#include <cstdio>
#include <string>

struct agent_mcp_stdio_server_options {
    std::string server_name = "llama-agent-mcp";
    std::string server_version = "0.1";
    std::string protocol_version = "2025-06-18";
    bool emit_malformed_tools_list = false;
    bool hang_on_tools_list = false;
    bool exit_after_initialize = false;
    std::function<bool(const agent_mcp_request_context &, const agent_mcp_json &, agent_mcp_json & result, std::string & error)> list_resources;
    std::function<bool(const agent_mcp_request_context &, const agent_mcp_json & params, agent_mcp_json & result, std::string & error)> read_resource;
    agent_mcp_method_reader skills;
    agent_mcp_caller_policy caller_policy;
    // Forwards to the configured daemon; this server owns no task execution or storage.
    std::function<bool(const agent_mcp_request_context &, const agent_mcp_json &,
        agent_mcp_json &, std::string &)> task_forward;

};

class agent_mcp_stdio_server {
public:
    explicit agent_mcp_stdio_server(
        agent_mcp_server_tool_registry registry,
        agent_mcp_stdio_server_options options = {});

    int run(FILE * input, FILE * output, FILE * diagnostics);

private:
    agent_mcp_server_tool_registry registry_;
    agent_mcp_stdio_server_options options_;
};
