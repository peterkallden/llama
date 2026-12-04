// Exercise the shared assignment owner through injected dispatcher callbacks;
// no model, subprocess, scheduler or production storage is involved.
#include "tools/agent/runtime/agent-assignment-operation.h"
#include "agent/operation-review.h"
#include "tools/agent/host/agent-host-config.h"
#include "tools/agent/runtime/agent-host-operation-service.h"
#include "tools/agent/runtime/agent-host-operation-control.h"
#include "tools/agent/daemon/agent-daemon-adapter.h"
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
        {
            agent_host_config config;
            std::string config_error;
            const json input = {{"tools", {{"profiles", {{"review-profile", {{"allow_policy_gated_writes", false},
                {"operation_reviews", {{"workspace.patch", "ask"}, {"development.test", "deny"}}}}}}}}}};
            check(parse_agent_host_config_json(input, config, config_error), "review configuration rejected");
            const auto serialized = agent_host_config_to_json(config);
            check(serialized["tools"]["profiles"]["review-profile"]["operation_reviews"]["workspace.patch"] == "ask" &&
                serialized["tools"]["profiles"]["review-profile"]["allow_policy_gated_writes"] == false, "review configuration widened or lost policy");
            auto invalid = input; invalid["tools"]["profiles"]["review-profile"]["operation_reviews"]["workspace.patch"] = "auto-approve";
            check(!parse_agent_host_config_json(invalid, config, config_error), "unknown review mode accepted");
        }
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
        check(!state->supports_host_review(), "ordinary assignment gained a trusted review surface");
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
        auto records = std::make_shared<agent_operation_store>(60000, 250, nullptr,
            [] { return int64_t(1000); }, false);
        agent_host_operation_service host(records);
        std::shared_ptr<const void> configuration = std::make_shared<const int>(1);
        host.bind_driver(driver, [&] { return configuration; });
        command.request_id = "native-assignment";
        command.turn->request.turn.namespace_id = owner.namespace_id;
        command.turn->request.turn.project_id = owner.project_id;
        command.turn->request.turn.session_id = "session";
        agent_operation_snapshot snapshot;
        const auto before_host = submits;
        check(host.submit(command, owner, "fingerprint", snapshot, error), "host admission failed");
        const auto task_id = snapshot.task_id;
        check(snapshot.session_id == "session", "operation lost session identity");
        check(host.submit(command, owner, "fingerprint", snapshot, error) && submits == before_host + 1,
            "duplicate host admission dispatched twice");
        check(!host.submit(command, owner, "changed-input", snapshot, error), "request ID rebound to changed input");
        check(!host.get(task_id, owner, "other-session", snapshot), "wrong session read operation");
        check(!host.get(task_id, stranger, "session", snapshot), "wrong project read operation");
        const auto host_state = resumed->turn->request.turn.execution_control.interaction;
        check(host_state->require("host-question", question(), "", "", error,
            common_agent_interaction_origin::native_question), "host question failed");
        host_state->checkpoint({"plan", "turn", 7, {3, 4, 2, 8}, 1, 0});
        promise->set_value(waiting);
        records->refresh();
        check(host.get(task_id, owner, "session", snapshot) && snapshot.status == agent_operation_status::input_required,
            "host question not exposed through shared store");
        const json reply = {{"answer", {{"action", "accept"}, {"content", {{"choice", "b"}}}}}};
        check(!host.respond(task_id, owner, "other-session", reply, error), "wrong session answered operation");
        check(host.respond(task_id, owner, "session", reply, error) && submits == before_host + 2,
            "host answer did not resume exactly once");
        check(host.respond(task_id, owner, "session", reply, error) && submits == before_host + 2,
            "duplicate host answer resumed twice");
        completed.result.ok = true;
        promise->set_value(completed);
        records->refresh();
        check(host.get(task_id, owner, "session", snapshot) && snapshot.status == agent_operation_status::completed,
            "host completion missing");
        daemon_options host_options;
        common_agent_daemon_tool_payload control;
        control.tool_name = "_host.interactions";
        control.session.session_id = "session";
        control.arguments_json = json{{"operation", "get"}, {"task_id", task_id}}.dump();
        agent_tool_result control_result;
        check(!agent_host_operation_control(host, host_options, control, control_result, error),
            "control accepted an unauthenticated payload");
        control.authenticated_caller = owner;
        check(agent_host_operation_control(host, host_options, control, control_result, error), "scoped read control failed");
        check(json::parse(control_result.content_json).at("task_id") == task_id, "control returned another assignment");
        control.session.session_id = "other-session";
        check(!agent_host_operation_control(host, host_options, control, control_result, error), "control crossed sessions");
        control.session.session_id = "session"; control.mcp_app_call = true;
        check(!agent_host_operation_control(host, host_options, control, control_result, error), "App accessed private control");
        control.mcp_app_call = false;
        control.authenticated_caller->tool_profile.clear();
        control.arguments_json = json{{"operation", "submit"}, {"created_at_ms", 1}, {"turn", json::object()}}.dump();
        check(!agent_host_operation_control(host, host_options, control, control_result, error) &&
            error.find("expired") != std::string::npos, "expired submission was admitted");
        command.request_id = "reviewed-assignment";
        command.turn->request.turn.allow_policy_gated_writes = true;
        check(host.submit(command, owner, "reviewed-fingerprint", snapshot, error), "review assignment admission failed");
        const auto reviewed_task = snapshot.task_id;
        auto reviewed_state = resumed->turn->request.turn.execution_control.interaction;
        check(reviewed_state->supports_host_review(), "native host lost its review surface");
        reviewed_state->bind_operation("plan:reviewed-step");
        const common_agent_prepared_operation prepared{"workspace.patch", {{"before", "hash-a"}, {"after", "hash-b"}}, {{"path", "file.cpp"}}};
        const auto review = common_agent_review_operation(reviewed_state, common_agent_operation_review_mode::ask, prepared);
        check(review.status == common_agent_operation_review_status::waiting, "review was not requested");
        reviewed_state->checkpoint({"plan", "turn", 7, {3, 4, 2, 8}, 1, 0});
        promise->set_value(waiting); records->refresh();
        const auto before_review = submits;
        check(!host.review(reviewed_task, owner, "session", "wrong-fingerprint", true, error), "wrong fingerprint reviewed");
        check(!host.review(reviewed_task, narrowed, "session", review.fingerprint, true, error), "revoked writes approved operation");
        const auto review_id = reviewed_state->pending()->requests.begin().key();
        check(!host.respond(reviewed_task, owner, "session", {{review_id, {{"action", "accept"}, {"content", {{"confirm", true}}}}}}, error),
            "ordinary host response approved operation");
        control.authenticated_caller = owner;
        control.read_only_only = true; control.allow_policy_gated_writes = true;
        control.arguments_json = json{{"operation", "review"}, {"task_id", reviewed_task}, {"fingerprint", review.fingerprint}, {"approved", true}}.dump();
        check(!agent_host_operation_control(host, host_options, control, control_result, error) && submits == before_review,
            "read-only control approved operation");
        control.read_only_only = false;
        check(agent_host_operation_control(host, host_options, control, control_result, error) && submits == before_review + 1,
            "trusted review did not resume once");
        check(agent_host_operation_control(host, host_options, control, control_result, error) && submits == before_review + 1,
            "duplicate review resumed again");
        const auto granted = common_agent_review_operation(reviewed_state, common_agent_operation_review_mode::ask, prepared);
        check(granted.user_approved && granted.dispatch && granted.dispatch() && !granted.dispatch(), "review dispatch grant not single-use");
        promise->set_value(completed); records->refresh();
        check(host.get(reviewed_task, owner, "session", snapshot) && snapshot.accepted_review_fingerprint == review.fingerprint,
            "review fingerprint not durable in operation record");
        command.request_id = "configuration-change";
        check(host.submit(command, owner, "new-fingerprint", snapshot, error), "second host admission failed");
        const auto guarded_task = snapshot.task_id;
        auto guarded_state = resumed->turn->request.turn.execution_control.interaction;
        check(guarded_state->require("guarded-question", question(), "", "", error), "guarded question failed");
        guarded_state->checkpoint({"plan", "turn", 7, {3, 4, 2, 8}, 1, 0});
        promise->set_value(waiting); records->refresh();
        configuration = std::make_shared<const int>(2);
        const auto before_reconfigured = submits;
        check(!host.respond(guarded_task, owner, "session", reply, error) && submits == before_reconfigured,
            "configuration change resumed an old assignment");
        check(host.get(guarded_task, owner, "session", snapshot) && snapshot.status == agent_operation_status::failed,
            "failed resume was not recorded");
        host.shutdown();
        check(!host.get(task_id, owner, "session", snapshot), "stopped service still accepts control");
        std::cout << "Assignment ownership, scope, suspension and single resume passed\n";
        return 0;
    } catch (const std::exception & exception) { std::cerr << exception.what() << '\n'; return 1; }
}
