#include "agent-host-operation-service.h"
#include "agent-assignment-observer.h"
#include <stdexcept>
#include "../daemon/agent-daemon-adapter.h"

agent_host_operation_service::agent_host_operation_service(std::shared_ptr<agent_operation_store> store)
    : store_(std::move(store)) {}
void agent_host_operation_service::bind_driver(agent_assignment_driver driver,
        std::function<std::shared_ptr<const void>()> policy_snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (driver_.submit) throw std::logic_error("Host operation driver is already bound");
    driver_ = std::move(driver); policy_snapshot_ = std::move(policy_snapshot);
}
std::shared_ptr<agent_operation_store> agent_host_operation_service::store() const {
    std::lock_guard<std::mutex> lock(mutex_); return store_;
}
bool agent_host_operation_service::submit(common_agent_daemon_command command, const agent_caller_policy & owner,
        const std::string & fingerprint, agent_operation_snapshot & snapshot, std::string & error) {
    // Serialize admission and retry lookup. No alternate request/job registry.
    std::lock_guard<std::mutex> lock(mutex_);
    if (!store_ || !driver_.submit || !command.turn || command.request_id.empty() || fingerprint.empty() ||
            owner.caller_id.empty() || owner.namespace_id.empty()) {
        error = "Host assignment admission is unavailable or invalid"; return false;
    }
    auto & request = command.turn->request.turn;
    if (request.namespace_id != owner.namespace_id || request.project_id != owner.project_id || request.session_id.empty()) {
        error = "Host assignment scope does not match its caller"; return false;
    }
    for (const auto & existing : store_->list(&owner)) {
        if (existing.request_id != command.request_id) continue;
        if (existing.session_id != request.session_id || existing.request_fingerprint != fingerprint) {
            error = "Assignment request ID is already bound to different input"; return false;
        }
        snapshot = existing; error.clear(); return true;
    }
    request.allowed_exposed_tool_names = owner.allowed_tools;
    request.allow_policy_gated_writes = owner.allow_writes && request.allow_policy_gated_writes.value_or(false);
    const auto session = request.session_id;
    const auto turn = request.turn_id;
    const auto id = command.request_id;
    auto driver = driver_;
    if (policy_snapshot_) {
        auto submit = driver.submit;
        auto current = policy_snapshot_;
        auto expected = current();
        driver.submit = [submit, current, expected](const auto & input, auto & handle, auto & e, auto admit) {
            if (current() != expected) { e = "Host configuration changed; assignment is not replayed"; return false; }
            return submit(input, handle, e, std::move(admit));
        };
    }
    return store_->create_external(owner, "", id, turn,
        [command = std::move(command), owner, driver = std::move(driver)](auto admit, auto & observer, auto & e) {
            return agent_assignment_observe(command, owner, true, driver, std::move(admit),
                [](const common_agent_daemon_completion & outcome, auto & completion, std::string &) {
                    completion.result = make_agent_daemon_command_response(outcome.result);
                    completion.result["isError"] = !outcome.ok;
                }, observer, e, common_agent_interaction_host_surface::trusted_review);
        }, snapshot, error, 0, fingerprint, session);
}
bool agent_host_operation_service::get(const std::string & id, const agent_caller_policy & owner,
        const std::string & session, agent_operation_snapshot & snapshot) const {
    const auto operations = store();
    return operations && !session.empty() && operations->get(id, snapshot, &owner) &&
        snapshot.session_id == session;
}
bool agent_host_operation_service::respond(const std::string & id, const agent_caller_policy & owner,
        const std::string & session, const agent_operation_json & replies, std::string & error) {
    agent_operation_snapshot snapshot;
    if (!get(id, owner, session, snapshot)) { error = "Assignment is unavailable in this session"; return false; }
    const auto operations = store();
    if (!operations) { error = "Host operation service has stopped"; return false; }
    return operations->update(id, replies, owner, error);
}
bool agent_host_operation_service::review(const std::string & id, const agent_caller_policy & owner,
        const std::string & session, const std::string & fingerprint, bool approve, std::string & error) {
    agent_operation_snapshot snapshot;
    if (!owner.allow_writes || !get(id, owner, session, snapshot) || fingerprint.empty()) {
        error = "Prepared operation is unavailable for host review"; return false;
    }
    if (snapshot.status != agent_operation_status::input_required) {
        if (snapshot.status != agent_operation_status::cancelled && snapshot.accepted_review_fingerprint == fingerprint &&
                snapshot.accepted_input_authority == common_agent_interaction_reply_authority::first_party_user && snapshot.accepted_inputs.size() == 1) {
            const auto & reply = snapshot.accepted_inputs.begin().value();
            const bool same = approve ? reply.value("action", std::string()) == "accept" &&
                reply.value("content", agent_operation_json::object()).value("confirm", false) : reply.value("action", std::string()) == "decline";
            if (same) { error.clear(); return true; }
        }
        error = "Prepared operation is no longer waiting for review"; return false;
    }
    if (snapshot.interaction_origin != common_agent_interaction_origin::policy_approval || snapshot.input_requests.size() != 1) {
        error = "This interaction is not a prepared operation review"; return false;
    }
    const auto & request = snapshot.input_requests.begin().value();
    const auto metadata = request.at("params").value("_meta", agent_operation_json::object());
    if (!metadata.is_object() || !metadata.contains("io.llama-agent/interaction") || !metadata["io.llama-agent/interaction"].is_object() ||
            metadata["io.llama-agent/interaction"].value("fingerprint", std::string()) != fingerprint) {
        error = "Prepared operation fingerprint changed; review its current contents"; return false;
    }
    const auto operations = store();
    if (!operations) { error = "Host operation service has stopped"; return false; }
    agent_operation_json response = {{"action", approve ? "accept" : "decline"}};
    if (approve) response["content"] = {{"confirm", true}};
    return operations->update(id, {{snapshot.input_requests.begin().key(), response}}, owner, error,
        common_agent_interaction_reply_authority::first_party_user);
}
bool agent_host_operation_service::cancel(const std::string & id, const agent_caller_policy & owner,
        const std::string & session, std::string & error) {
    agent_operation_snapshot snapshot;
    if (!get(id, owner, session, snapshot)) { error = "Assignment is unavailable in this session"; return false; }
    const auto operations = store();
    if (!operations || !operations->cancel(id, &owner)) { error = "Assignment cancellation failed"; return false; }
    error.clear(); return true;
}
void agent_host_operation_service::shutdown() {
    std::shared_ptr<agent_operation_store> operations;
    { std::lock_guard<std::mutex> lock(mutex_); operations = std::move(store_); driver_ = {}; }
    if (!operations) return;
    for (const auto & snapshot : operations->list()) operations->cancel(snapshot.task_id);
}
