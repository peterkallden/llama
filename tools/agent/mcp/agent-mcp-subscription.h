#pragma once
#include "agent-mcp-server-protocol.h"
#include <functional>
#include <map>

// A bounded projection over existing authorized readers. It stores hashes, not
// another event log or resource database. Slow consumers coalesce to current
// committed state and reconnect by reading current state, without replay cursors.
class agent_mcp_subscription {
public:
    using read = std::function<bool(const std::string &, const agent_mcp_json &, agent_mcp_json &, std::string &)>;
    using send = std::function<bool(const agent_mcp_json &)>;
    bool open(const agent_mcp_request_context &, const agent_mcp_json &, const read &, std::string &);
    agent_mcp_json acknowledgement() const;
    agent_mcp_json completion() const;
    bool poll(const read &, const send &, std::string &);
private:
    struct watch { std::string method, notification, parameter, value, digest; };
    agent_mcp_json id_;
    agent_mcp_json accepted_ = agent_mcp_json::object();
    std::vector<watch> watches_;
    bool opened_ = false;
    agent_mcp_json metadata() const;
};
