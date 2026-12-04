#include "tools/agent/mcp/agent-mcp-task.h"
#include "tools/agent/mcp/agent-mcp-task-dispatch.h"
#ifdef LLAMA_MEMORY_USE_COZO
#include "tools/agent/data/agent-data-store-cozo.h"
#endif
#include <filesystem>
#include <iostream>
#include <stdexcept>

static void check(bool valid, const std::string & why) { if (!valid) throw std::runtime_error(why); }
class fixture_store : public common_agent_data_store {
public:
    std::map<std::string, common_agent_task_row> rows;
    bool fail = false;
    bool supports_task_records() const override { return true; }
    bool execute(const std::string &, const std::string &, std::string &, std::string &) override { return false; }
    bool load_task_records(std::vector<common_agent_task_row> & out, std::string &) override {
        out.clear(); for (const auto & p : rows) out.push_back(p.second); return true;
    }
    bool publish_task_record(const common_agent_task_row & in, uint64_t expected, common_agent_task_row & out, std::string & error) override {
        if (fail || (rows.count(in.id) ? rows[in.id].revision : 0) != expected) { error = "fixture CAS/storage failure"; return false; }
        out = {in.id, expected + 1, in.payload}; rows[in.id] = out; return true;
    }
    bool erase_task_record(const std::string & id, uint64_t expected, std::string &) override {
        if (fail || !rows.count(id) || rows[id].revision != expected) return false;
        rows.erase(id); return true;
    }
};
static void contracts(common_agent_data_store & backend, fixture_store * faults = nullptr) {
    int64_t now = 100000; int submits = 0, cancels = 0; bool ready = false;
    agent_mcp_caller_policy owner; owner.caller_id = "owner"; owner.namespace_id = "ns"; owner.project_id = "project";
    auto other = owner; other.project_id = "other";
    agent_mcp_task_completion completion;
    completion.result = {{"isError", true}, {"content", agent_mcp_json::array()}};
    const auto submit = [&](agent_mcp_task_store::admission admit, agent_mcp_task_operation & operation, std::string & error) {
        if (!admit(error)) return false;
        ++submits;
        operation.poll = [&](bool & done, agent_mcp_task_completion & value, std::string &) { done = ready; value = completion; return true; };
        operation.cancel = [&](std::string &) { ++cancels; return true; };
        return true;
    };
    std::string finished_id, interrupted_id;
    {
        agent_mcp_task_store store(1000, 10, &backend, [&] { return now; }, false);
        agent_mcp_task_snapshot task; std::string error;
        if (faults) {
            faults->fail = true;
            check(!store.create_external(owner, "delegate_task", "request", "turn", submit, task, error) && submits == 0, "storage failure executed work");
            faults->fail = false;
        }
        check(store.create_external(owner, "delegate_task", "request", "turn", submit, task, error), error);
        finished_id = task.task_id;
        agent_mcp_request_context context; context.modern = true; context.version = "2026-07-28"; context.caller = owner;
        agent_mcp_json reply;
        const agent_mcp_json get = {{"jsonrpc", "2.0"}, {"id", 1}, {"method", "tasks/get"}, {"params", {{"taskId", finished_id}}}};
        agent_mcp_dispatch_task_request(&store, context, get, reply);
        check(reply["error"]["code"] == -32021, "missing capability was accepted");
        context.client_capabilities = {{"extensions", {{"io.modelcontextprotocol/tasks", agent_mcp_json::object()}}}};
        agent_mcp_dispatch_task_request(&store, context, get, reply);
        check(reply["result"]["status"] == "working", "task get did not return current state");
        auto update = get; update["method"] = "tasks/update"; update["params"]["inputResponses"] = {{"never-issued", {{"action", "accept"}}}};
        agent_mcp_dispatch_task_request(&store, context, update, reply);
        check(reply["result"]["resultType"] == "complete" && submits == 1, "update executed work or rejected ignorable keys");
        auto unsupported = get; unsupported["method"] = "tasks/result";
        agent_mcp_dispatch_task_request(&store, context, unsupported, reply);
        check(reply["error"]["code"] == -32601, "modern legacy method was accepted");
        auto creation = agent_mcp_make_json_rpc_result(1, agent_mcp_render_modern_task(task, true));
        agent_mcp_adapt_response(context, "tools/call", creation);
        check(creation["result"]["resultType"] == "task", "response adaptation overwrote task creation");

        check(!store.get(finished_id, task, &other) && store.list(&other).empty() && !store.cancel(finished_id, &other), "cross-project task access");
        check(store.cancel(finished_id, &owner) && cancels == 1, "cancel not forwarded");
        check(store.get(finished_id, task, &owner) && task.status == agent_mcp_task_status::working, "cancel intent claimed terminal cancellation");
        ready = true;
        if (faults) faults->fail = true;
        store.refresh();
        if (faults) {
            check(store.get(finished_id, task, &owner) && task.status == agent_mcp_task_status::working, "unpersisted terminal result was published");
            faults->fail = false; store.refresh();
        }
        check(store.get(finished_id, task, &owner) && task.status == agent_mcp_task_status::completed, "tool error mapped to protocol failure");
        check(agent_mcp_render_modern_task(task)["result"]["isError"] == true && agent_mcp_render_task_snapshot(task)["status"] == "failed", "era result mapping changed");
        check(store.cancel(finished_id, &owner) && cancels == 1, "late cancellation overwrote completion");
        ready = false;
        check(store.create_external(owner, "delegate_task", "pending-request", "pending-turn", submit, task, error, 0, "fingerprint", "native-session"), error);
        interrupted_id = task.task_id;
    }
    {
        agent_mcp_task_store reopened(1000, 10, &backend, [&] { return now; }, false);
        agent_mcp_task_snapshot task;
        check(reopened.get(finished_id, task, &owner) && task.status == agent_mcp_task_status::completed, "lost persisted result");
        check(reopened.get(interrupted_id, task, &owner) && task.status == agent_mcp_task_status::failed && task.protocol_error["code"] == -32603, "restart did not interrupt resident work");
        check(task.session_id == "native-session" && task.request_fingerprint == "fingerprint",
            "restart lost the assignment session binding");
        check(submits == 2, "restart replayed operation");
        now += 1001; reopened.refresh();
        check(!reopened.get(finished_id, task, &owner) && reopened.list(&owner).empty(), "expired task is visible");
    }
    std::vector<common_agent_task_row> rows; std::string error;
    check(backend.load_task_records(rows, error) && rows.empty(), "TTL did not clean terminal storage");
}
static void interactions() {
    fixture_store backend; agent_mcp_task_store store(60000, 10, &backend, {}, false);
    agent_mcp_caller_policy owner; owner.caller_id = "owner"; owner.project_id = "project";
    auto interaction = std::make_shared<common_agent_interaction_state>();
    agent_mcp_json questions = {{"target", {{"method", "elicitation/create"}, {"params", {{"mode", "form"}, {"message", "Select target"},
        {"requestedSchema", {{"type", "object"}, {"properties", {{"name", {{"type", "string"}, {"enum", agent_mcp_json::array({"a", "b"})}}}}},
            {"required", agent_mcp_json::array({"name"})}}}}}}}};
    const auto confirmation = questions["target"]; questions["confirm"] = confirmation;
    std::string error; check(interaction->require("op", questions, "opaque", "", error, common_agent_interaction_origin::native_question), error);
    int resumes = 0, effects = 0; bool finished = false;
    agent_mcp_task_snapshot task;
    check(store.create_external(owner, "delegate_task", "request", "turn", [&](auto admit, auto & operation, std::string & e) {
        if (!admit(e)) return false;
        operation.interaction = interaction;
        operation.poll = [&](bool & ready, auto & completion, std::string &) {
            ready = true; if (finished) completion.result = {{"isError", false}, {"content", agent_mcp_json::array()}}; return true;
        };
        operation.resume = [&](const auto & policy, std::string &) {
            check(policy.project_id == owner.project_id && interaction->responses("op").has_value(), "resume lost authority or answer");
            ++resumes; ++effects; finished = true; return true;
        };
        operation.cancel = [&](std::string &) { interaction->cancel(); return true; };
        return true;
    }, task, error), error);
    store.refresh(); check(store.get(task.task_id, task, &owner) && task.status == agent_mcp_task_status::input_required, "input wait became terminal");
    check(agent_mcp_render_modern_task(task)["inputRequests"] == questions, "input projection lost questions");
    check(task.interaction_origin == common_agent_interaction_origin::native_question, "host interaction origin lost");
    const agent_mcp_json reply = {{"target", {{"action", "accept"}, {"content", {{"name", "a"}}}}}};
    auto wrong = owner; wrong.project_id = "other";
    check(!store.update(task.task_id, reply, wrong, error) && !resumes, "cross-project reply resumed work");
    check(!store.update(task.task_id, {{"target", {{"action", "accept"}, {"content", {{"name", "x"}}}}}}, owner, error), "invalid response accepted");
    backend.fail = true; check(!store.update(task.task_id, reply, owner, error) && !effects && !interaction->ready(), "storage failure resumed side effect");
    backend.fail = false;
    check(store.update(task.task_id, reply, owner, error), error);
    check(!resumes && !effects && interaction->pending()->requests.contains("confirm"), "partial reply resumed early");
    check(store.get(task.task_id, task, &owner) && task.status == agent_mcp_task_status::input_required && task.input_requests.size() == 1, "partial Task state was not retained");
    check(store.update(task.task_id, reply, owner, error), "partial duplicate was not acknowledged");
    const agent_mcp_json remaining = {{"confirm", {{"action", "accept"}, {"content", {{"name", "b"}}}}}};
    check(store.update(task.task_id, remaining, owner, error), error);
    check(store.update(task.task_id, remaining, owner, error), "duplicate reply was not acknowledged");
    store.refresh(); check(store.get(task.task_id, task, &owner) && task.status == agent_mcp_task_status::completed && effects == 1 && resumes == 1, "side effect repeated or completion lost");
}
static void policy_review_authority(common_agent_data_store & backend) {
    int64_t now = 100000;
    std::string reviewed_id;
    const std::string fingerprint = "sha256:" + std::string(64, 'a');
    agent_mcp_caller_policy owner; owner.caller_id = "reviewer"; owner.allow_writes = true;
    {
        agent_mcp_task_store store(1000, 10, &backend, [&] { return now; }, false);
        auto state = std::make_shared<common_agent_interaction_state>(common_agent_interaction_host_surface::trusted_review);
        agent_mcp_json questions = {{"review", {{"method", "elicitation/create"}, {"params", {{"message", "Review prepared operation"},
            {"requestedSchema", {{"type", "object"}, {"properties", {{"confirm", {{"type", "boolean"}}}}}, {"required", {"confirm"}}}}}}}}};
        questions["review"]["params"]["_meta"] = {{"io.llama-agent/interaction", {{"fingerprint", fingerprint}}}};
        std::string error;
        check(state->require("prepared-operation", questions, "fingerprint", "", error,
            common_agent_interaction_origin::policy_approval), error);
        int resumes = 0;
        bool finished = false;
        agent_mcp_task_snapshot task;
        check(store.create_external(owner, "delegate_task", "review-request", "turn", [&](auto admit, auto & observer, auto & e) {
            if (!admit(e)) return false;
            observer.interaction = state;
            observer.poll = [&](bool & ready, auto & completion, auto &) {
                ready = true; if (finished) completion.result = {{"isError", false}}; return true;
            };
            observer.resume = [&](const auto &, auto &) {
                agent_mcp_task_snapshot persisted;
                check(store.get(task.task_id, persisted, &owner) &&
                    persisted.accepted_input_authority == common_agent_interaction_reply_authority::first_party_user &&
                    persisted.accepted_review_fingerprint == fingerprint && !persisted.accepted_inputs.empty(), "review authority was not durable before resume");
                ++resumes; finished = true; return true;
            };
            return true;
        }, task, error), error);
        store.refresh();
        const agent_mcp_json reply = {{"review", {{"action", "accept"}, {"content", {{"confirm", true}}}, {"authority", "first_party_user"}}}};
        check(!store.update(task.task_id, reply, owner, error) && resumes == 0, "ordinary Task update approved operation");
        auto read_only = owner; read_only.allow_writes = false;
        check(!store.update(task.task_id, reply, read_only, error, common_agent_interaction_reply_authority::first_party_user) && resumes == 0,
            "revoked write ceiling approved operation");
        check(store.update(task.task_id, reply, owner, error, common_agent_interaction_reply_authority::first_party_user) && resumes == 1,
            "trusted review did not resume");
        check(store.update(task.task_id, reply, owner, error) && resumes == 1, "duplicate review resumed twice");
        store.refresh(); reviewed_id = task.task_id;
    }
    {
        agent_mcp_task_store reopened(1000, 10, &backend, [&] { return now; }, false);
        agent_mcp_task_snapshot restored;
        check(reopened.get(reviewed_id, restored, &owner) && restored.accepted_review_fingerprint == fingerprint &&
            restored.accepted_input_authority == common_agent_interaction_reply_authority::first_party_user &&
            restored.status == agent_mcp_task_status::completed, "restart lost durable review provenance");
        now += 1001; reopened.refresh();
    }
}
int main() {
    check(agent_mcp_task_request_fingerprint("tool", agent_mcp_json{{"a", 1}, {"b", 2}}) ==
        agent_mcp_task_request_fingerprint("tool", agent_mcp_json{{"b", 2}, {"a", 1}}), "object order changed request identity");
    fixture_store memory; contracts(memory, &memory);
    interactions();
    fixture_store reviewed_backend; policy_review_authority(reviewed_backend);
    {
        fixture_store backend;
        agent_mcp_task_store store(1000, 10, &backend, {}, false);
        agent_mcp_caller_policy owner; owner.caller_id = "owner";
        agent_mcp_task_snapshot task; std::string error; int cancellations = 0;
        check(store.create_external(owner, "delegate_task", "request", "turn",
            [&](auto admit, auto & operation, std::string & e) {
                if (!admit(e)) return false;
                const auto listed = store.list(&owner);
                check(listed.size() == 1 && store.cancel(listed[0].task_id, &owner), "early cancellation failed");
                operation.poll = [](bool & ready, auto &, std::string &) { ready = false; return true; };
                operation.cancel = [&](std::string &) { ++cancellations; return true; };
                return true;
            }, task, error), error);
        check(cancellations == 1 && task.cancellation_requested, "admission/observer cancellation race lost intent");
    }

#ifdef LLAMA_MEMORY_USE_COZO
    const auto path = std::filesystem::temp_directory_path() / agent_mcp_new_operation_id();
    {
        common_agent_cozo_data_store cozo; std::string error; check(cozo.open(path.string(), error), error); contracts(cozo); policy_review_authority(cozo);
    }
    {
        common_agent_cozo_data_store cozo; std::string error; check(cozo.open(path.string(), error), error);
        std::vector<common_agent_task_row> rows; check(cozo.load_task_records(rows, error) && rows.empty(), "Cozo restart lost cleanup");
        common_agent_task_row published;
        check(cozo.publish_task_record({"cas", 0, "{}"}, 0, published, error), error);
        check(!cozo.publish_task_record({"cas", 0, "{}"}, 0, published, error), "CAS accepted stale creation");
        check(!cozo.erase_task_record("cas", 9, error), "CAS deleted a new revision");
    }
    std::filesystem::remove(path);
#endif
    std::cout << "MCP task ownership, persistence, cancellation, recovery and TTL contracts passed\n";
}
