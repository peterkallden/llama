#pragma once
// Owns one dispatcher-backed assignment across input suspension. This object
// creates no worker/store and grants no authority. The durable operation owner
// must persist accepted input before calling resume. MCP and web share it.
#include "../daemon/agent-daemon-dispatcher.h"
#include "../host/agent-caller-policy.h"
#include "agent/interaction.h"

struct agent_assignment_driver {
    std::function<bool(const common_agent_daemon_command &, common_agent_daemon_operation &,
        std::string &, common_agent_daemon_dispatcher::admission)> submit;
    std::function<bool(const common_agent_daemon_command &, std::string &)> cancel;
};
agent_assignment_driver agent_assignment_dispatcher_driver(common_agent_daemon_dispatcher &);

class agent_assignment_operation {
public:
    agent_assignment_operation(common_agent_daemon_command command, agent_caller_policy owner,
        bool supports_input, agent_assignment_driver driver,
        common_agent_interaction_host_surface = common_agent_interaction_host_surface::ordinary);
    bool start(common_agent_daemon_dispatcher::admission, std::string & error);
    bool poll(bool & ready, common_agent_daemon_completion &, std::string & error);
    bool resume(const agent_caller_policy &, std::string & error);
    bool cancel(std::string & error);
    std::shared_ptr<common_agent_interaction_state> interaction() const { return interaction_; }
private:
    mutable std::mutex mutex_;
    common_agent_daemon_command command_;
    agent_caller_policy owner_;
    agent_assignment_driver driver_;
    common_agent_daemon_operation handle_;
    std::shared_ptr<common_agent_interaction_state> interaction_;
    std::optional<std::chrono::steady_clock::duration> compute_remaining_;
    bool write_ceiling_ = false;
    bool started_ = false;
    bool suspended_ = false;
    bool cancelled_ = false;
};
