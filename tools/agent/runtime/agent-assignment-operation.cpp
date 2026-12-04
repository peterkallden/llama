#include "agent-assignment-operation.h"
#include <algorithm>

agent_assignment_driver agent_assignment_dispatcher_driver(common_agent_daemon_dispatcher & dispatcher) {
    return {
        [&dispatcher](const auto & command, auto & handle, auto & error, auto admit) {
            return dispatcher.submit(command, handle, error, std::move(admit));
        },
        [&dispatcher](const auto & command, auto & error) {
            common_agent_daemon_command_result result;
            return dispatcher.execute(command, result, error);
        }
    };
}
agent_assignment_operation::agent_assignment_operation(common_agent_daemon_command command,
        agent_caller_policy owner, bool supports_input, agent_assignment_driver driver, common_agent_interaction_host_surface surface)
    : command_(std::move(command)), owner_(std::move(owner)), driver_(std::move(driver)),
      interaction_(std::make_shared<common_agent_interaction_state>(supports_input ? surface : common_agent_interaction_host_surface::ordinary)) {
    write_ceiling_ = command_.turn && command_.turn->request.turn.allow_policy_gated_writes.value_or(false) && owner_.allow_writes;
    if (supports_input && command_.turn) command_.turn->request.turn.execution_control.interaction = interaction_;
}
bool agent_assignment_operation::start(common_agent_daemon_dispatcher::admission admit, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (started_ || cancelled_ || !command_.turn || !driver_.submit) { error = "Assignment cannot be admitted"; return false; }
    if (!driver_.submit(command_, handle_, error, std::move(admit))) return false;
    started_ = true; error.clear(); return true;
}
bool agent_assignment_operation::poll(bool & ready, common_agent_daemon_completion & outcome, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    error.clear();
    ready = started_ && handle_.ready();
    if (!ready) return true;
    outcome = handle_.completion.get();
    if (!outcome.infrastructure_error.empty()) return true;
    if (outcome.result.turn_result.input_required && interaction_->pending()) {
        if (!interaction_->continuation()) {
            interaction_->cancel(); error = "Assignment input has no valid continuation checkpoint"; return false;
        }
        if (outcome.result.turn_result.research_workspace_checkpoint)
            command_.turn->request.turn.research_workspace_seed = outcome.result.turn_result.research_workspace_checkpoint->workspace;
        if (!suspended_) {
            auto & control = command_.turn->request.turn.execution_control;
            if (control.deadline) compute_remaining_ = std::max(std::chrono::steady_clock::duration::zero(),
                *control.deadline - std::chrono::steady_clock::now());
            control.deadline.reset(); suspended_ = true;
        }
        error.clear(); return true;
    }
    // Never present a question with no valid runtime continuation.
    if (interaction_->pending()) interaction_->cancel();
    interaction_->release_resources();
    return true;
}
bool agent_assignment_operation::resume(const agent_caller_policy & policy, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (policy.caller_id != owner_.caller_id || policy.audience != owner_.audience ||
            policy.namespace_id != owner_.namespace_id || policy.project_id != owner_.project_id ||
            policy.allowed_tools != owner_.allowed_tools || policy.tool_profile != owner_.tool_profile) {
        error = "Assignment authority changed while awaiting input"; return false;
    }
    if (!started_ || !suspended_ || cancelled_ || !interaction_->ready() || !interaction_->continuation()) {
        error = "Assignment continuation is cancelled, expired or missing"; return false;
    }
    auto & turn = command_.turn->request.turn;
    if (turn.execution_control.should_stop()) { error = "Assignment continuation is cancelled or expired"; return false; }
    turn.allow_policy_gated_writes = write_ceiling_ && policy.allow_writes;
    if (compute_remaining_) turn.execution_control.deadline = std::chrono::steady_clock::now() + *compute_remaining_;
    suspended_ = false;
    return driver_.submit(command_, handle_, error, {});
}
bool agent_assignment_operation::cancel(std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (cancelled_) { error.clear(); return true; }
    cancelled_ = true; interaction_->cancel();
    if (!command_.turn) { error.clear(); return true; }
    const auto & turn = command_.turn->request.turn;
    if (turn.execution_control.cancellation) turn.execution_control.cancellation->request_cancel("Assignment cancellation requested");
    common_agent_daemon_command command; command.type = common_agent_daemon_command_type::cancel_turn;
    command.request_id = "cancel-" + command_.request_id; command.cancel = common_agent_daemon_cancel_payload{};
    command.cancel->target_request_id = command_.request_id; command.cancel->target_turn_id = turn.turn_id;
    return !driver_.cancel || driver_.cancel(command, error);
}
