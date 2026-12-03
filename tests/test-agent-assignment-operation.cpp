// Exercise the shared assignment owner through injected dispatcher callbacks;
// no model, subprocess, scheduler or production storage is involved.
#include "tools/agent/runtime/agent-assignment-operation.h"
#include <iostream>
#include <stdexcept>

namespace {
using json = nlohmann::ordered_json;
void check(bool value, const char * message) { if (!value) throw std::runtime_error(message); }
json question() { return {{"answer", {{"method", "elicitation/create"}, {"params", {{"message", "Choose"},
    {"requestedSchema", {{"type", "object"}, {"properties", {{"choice", {{"type", "string"}}}}}, {"required", {"choice"}}}}}}}}}; }
}
int main() {
    try {
        agent_caller_policy owner{"caller", "agent", "local", "project", "analysis", {}, true};
        common_agent_daemon_command command; command.request_id = "assignment";
        command.turn.emplace(); command.turn->request.turn.turn_id = "turn";
        command.turn->request.turn.allow_policy_gated_writes = true;
        command.turn->request.turn.execution_control.deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        const auto initial_deadline = command.turn->request.turn.execution_control.deadline;
        int submits = 0, cancels = 0, admissions = 0;
        std::shared_ptr<std::promise<common_agent_daemon_completion>> promise;
        std::optional<common_agent_daemon_command> resumed;
        agent_assignment_driver driver;
        driver.submit = [&](const auto & request, auto & handle, auto & error, auto admit) {
            if (admit && !admit(error)) return false;
            ++submits; resumed = request; promise = std::make_shared<std::promise<common_agent_daemon_completion>>();
            handle.completion = promise->get_future().share(); return true;
        };
        driver.cancel = [&](const auto &, auto &) { ++cancels; return true; };
        agent_assignment_operation operation(command, owner, true, driver); std::string error;
        check(operation.start([&](auto &) { ++admissions; return true; }, error), "admission failed");
        check(!operation.start({}, error) && submits == 1 && admissions == 1, "duplicate start executed");
        bool ready = true; common_agent_daemon_completion outcome;
        check(operation.poll(ready, outcome, error) && !ready, "unfinished work reported ready");
        auto state = operation.interaction();
        check(state == resumed->turn->request.turn.execution_control.interaction, "assignment uses another interaction state");
        check(state->require("op", question(), "", "", error), "question rejected");
        state->checkpoint({"plan", "turn", 7, {3, 4, 2, 8}, 1, 0});
        common_agent_daemon_completion waiting; waiting.ok = true; waiting.result.turn_result.input_required = true;
        promise->set_value(waiting);
        check(operation.poll(ready, outcome, error) && ready && state->pending(), "input suspension missing");
        const auto pending = state->pending();
        check(state->apply(pending->revision, {{"answer", {{"action", "accept"}, {"content", {{"choice", "a"}}}}}}, error), "answer rejected");
        auto stranger = owner; stranger.project_id = "other";
        check(!operation.resume(stranger, error) && submits == 1, "wrong project resumed");
        auto changed_catalog = owner; changed_catalog.tool_profile = "other";
        check(!operation.resume(changed_catalog, error), "changed tool catalog resumed");
        auto narrowed = owner; narrowed.allow_writes = false;
        check(operation.resume(narrowed, error) && submits == 2, "valid answer did not resume");
        check(!resumed->turn->request.turn.allow_policy_gated_writes.value_or(false), "write authority widened");
        check(resumed->turn->request.turn.execution_control.deadline >= initial_deadline, "human wait consumed compute time");
        check(!operation.resume(narrowed, error) && submits == 2, "duplicate resume dispatched");
        common_agent_daemon_completion completed; completed.ok = true; promise->set_value(completed);
        check(operation.poll(ready, outcome, error) && ready, "completed result missing");
        check(state->continuation()->budget.tool_calls_remaining == 4, "continuation budget changed");
        check(operation.cancel(error) && operation.cancel(error) && cancels == 1, "cancellation not idempotent");
        command.turn->request.turn.allow_policy_gated_writes = false;
        agent_assignment_operation read_only(command, owner, true, driver);
        check(read_only.start({}, error), "read-only assignment admission failed");
        auto read_state = read_only.interaction();
        check(read_state->require("read-only-op", question(), "", "", error), "read-only question failed");
        read_state->checkpoint({"plan", "turn", 7, {3, 4, 2, 8}, 1, 0});
        promise->set_value(waiting);
        check(read_only.poll(ready, outcome, error), "read-only suspension failed");
        check(read_state->apply(read_state->pending()->revision,
            {{"answer", {{"action", "accept"}, {"content", {{"choice", "a"}}}}}}, error), "read-only answer failed");
        check(read_only.resume(owner, error) && !resumed->turn->request.turn.allow_policy_gated_writes.value_or(false),
            "read-only command ceiling widened to caller ceiling");
        std::cout << "Assignment ownership, scope, suspension and single resume passed\n";
        return 0;
    } catch (const std::exception & exception) { std::cerr << exception.what() << '\n'; return 1; }
}
