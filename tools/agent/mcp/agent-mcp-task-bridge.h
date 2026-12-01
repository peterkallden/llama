#pragma once
#include "agent-mcp-http-transport.h"
#include "agent-mcp-server-protocol.h"
#include "../host/agent-host-mcp-provider-config.h"
#include <mutex>

// A narrow stdio adapter to a configured daemon provider. The daemon owns all
// tasks and authorization; this object owns no jobs, results, or task database.
class agent_mcp_task_bridge {
public:
    explicit agent_mcp_task_bridge(agent_host_mcp_provider_config provider);
    bool initialize(std::string & error);
    const std::vector<std::string> & operations() const { return operations_; }
    bool forward(const agent_mcp_request_context &, const agent_mcp_json & message,
        agent_mcp_json & response, std::string & error);
private:
    bool exchange(agent_mcp_json message, bool modern, const std::string & session,
        agent_mcp_json & reply, agent_mcp_http_response & http, std::string & error);
    bool legacy_session(const agent_mcp_request_context &, std::string & session, std::string & error, bool reset = false);
    agent_host_mcp_provider_config provider_;
    std::shared_ptr<agent_mcp_http_transport> transport_;
    std::vector<std::string> operations_;
    std::string token_;
    std::mutex mutex_;
    std::string session_;
    std::string capabilities_;
};
