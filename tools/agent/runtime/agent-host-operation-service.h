#pragma once

// Native host control over the existing durable operation lane. This service
// owns no executor; its driver submits to the daemon's normal dispatcher.
#include "agent-assignment-operation.h"
#include "agent-operation-store.h"

class agent_host_operation_service {
public:
    explicit agent_host_operation_service(std::shared_ptr<agent_operation_store>);
    // Bind once after the dispatcher exists; shutdown before destroying it.
    void bind_driver(agent_assignment_driver, std::function<std::shared_ptr<const void>()> policy_snapshot = {});
    bool submit(common_agent_daemon_command, const agent_caller_policy &,
        const std::string & fingerprint, agent_operation_snapshot &, std::string &);
    bool get(const std::string &, const agent_caller_policy &, const std::string & session,
        agent_operation_snapshot &) const;
    bool respond(const std::string &, const agent_caller_policy &, const std::string & session,
        const agent_operation_json &, std::string &);
    bool review(const std::string &, const agent_caller_policy &, const std::string & session,
        const std::string & fingerprint, bool approve, std::string &);
    bool cancel(const std::string &, const agent_caller_policy &, const std::string & session, std::string &);
    std::shared_ptr<agent_operation_store> store() const;
    void shutdown();
private:
    mutable std::mutex mutex_;
    std::shared_ptr<agent_operation_store> store_;
    agent_assignment_driver driver_;
    std::function<std::shared_ptr<const void>()> policy_snapshot_;
};
