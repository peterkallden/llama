#include "agent-assignment-observer.h"

bool agent_assignment_observe(common_agent_daemon_command command, const agent_caller_policy & owner,
        bool supports_input, agent_assignment_driver driver, agent_operation_store::admission admit,
        agent_assignment_result_renderer render, agent_operation_observer & observer, std::string & error,
        common_agent_interaction_host_surface surface) {
    if (!render) { error = "Assignment result renderer is missing"; return false; }
    auto state = std::make_shared<agent_assignment_operation>(std::move(command), owner, supports_input, std::move(driver), surface);
    if (!state->start(std::move(admit), error)) return false;
    observer.interaction = state->interaction();
    observer.poll = [state, render = std::move(render)](bool & ready, auto & completion, std::string & e) {
        common_agent_daemon_completion outcome;
        if (!state->poll(ready, outcome, e)) return false;
        if (!ready) return true;
        if (!outcome.infrastructure_error.empty()) {
            completion.protocol_error = {{"code", -32603}, {"message", "Agent executor failed"}}; return true;
        }
        if (outcome.result.turn_result.input_required && state->interaction()->pending()) return true;
        render(outcome, completion, e);
        completion.cancelled = outcome.result.turn_result.cancelled || outcome.result.event == "turn_cancelled";
        return true;
    };
    observer.resume = [state](const auto & policy, auto & e) { return state->resume(policy, e); };
    observer.cancel = [state](auto & e) { return state->cancel(e); };
    return true;
}
