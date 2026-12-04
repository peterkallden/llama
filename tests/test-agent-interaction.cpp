#include "agent/interaction.h"
#include "agent/interaction-native.h"
#include "agent/operation-review.h"
#include <iostream>
#include <stdexcept>
#include <thread>
#include <atomic>
using json = nlohmann::ordered_json;
static void check(bool valid, const char * message) { if (!valid) throw std::runtime_error(message); }
static json question() {
    return {{"answer", {{"method", "elicitation/create"}, {"params", {{"mode", "form"}, {"message", "Which target?"},
        {"requestedSchema", {{"type", "object"}, {"properties", {{"target", {{"type", "string"}, {"enum", json::array({"a", "b"})}}}}},
            {"required", json::array({"target"})}}}}}}}};
}
int main() {
    {
        common_agent_interaction_state review(common_agent_interaction_host_surface::trusted_review); std::string error; json accepted;
        check(review.require("prepared-operation", question(), "host-fingerprint", "", error,
            common_agent_interaction_origin::policy_approval), "host review rejected");
        const auto revision = review.pending()->revision;
        const json reply = {{"answer", {{"action", "accept"}, {"content", {{"target", "a"}}},
            {"authority", "first_party_user"}}}};
        check(!review.validate(reply, accepted, error) && accepted.empty(), "client text minted review authority");
        check(!review.apply(revision, reply, error) && review.pending(), "ordinary reply applied to host approval");
        check(review.validate(reply, accepted, error, common_agent_interaction_reply_authority::first_party_user),
            "trusted review validation failed");
        check(!accepted["answer"].contains("authority"), "untrusted authority field retained");
        check(review.apply(revision, accepted, error, common_agent_interaction_reply_authority::first_party_user),
            "trusted review apply failed");
        check(review.response_authority("prepared-operation") == common_agent_interaction_reply_authority::first_party_user,
            "trusted review provenance lost");
        check(review.native_answers().empty(), "policy approval became ordinary model context");
    }

    {
        using mode = common_agent_operation_review_mode;
        using status = common_agent_operation_review_status;
        const common_agent_prepared_operation operation{"workspace.patch", {{"source", "source-one"}, {"before", "hash-a"}, {"after", "hash-b"}},
            {{"path", "file.cpp"}, {"change", "Replace the prepared contents"}}};
        auto state = std::make_shared<common_agent_interaction_state>(common_agent_interaction_host_surface::trusted_review);
        auto ordinary = std::make_shared<common_agent_interaction_state>(); ordinary->bind_operation("ordinary-step");
        check(common_agent_review_operation(ordinary, mode::ask, operation).status == status::denied && !ordinary->pending(),
            "ordinary client was stranded in an unsupported host review");
        check(common_agent_review_operation(state, mode::deny, operation).status == status::denied && !state->pending(),
            "hard deny asked for approval");
        check(common_agent_review_operation({}, mode::allow, operation).status == status::permitted,
            "existing allow policy changed");
        check(common_agent_review_operation(state, mode::ask, operation).status == status::denied,
            "unbound assignment entered review");
        state->bind_operation("plan:prepared-step");
        const auto waiting = common_agent_review_operation(state, mode::ask, operation);
        check(waiting.status == status::waiting && !waiting.fingerprint.empty(), "prepared review not issued");
        check(common_agent_review_operation(state, mode::allow, operation).status == status::denied,
            "policy change bypassed an outstanding review");
        auto changed = operation; changed.identity["after"] = "different-hash";
        check(common_agent_review_operation(state, mode::ask, changed).status == status::denied,
            "changed operation silently reused or replaced review");
        const auto pending = state->pending();
        const auto id = pending->requests.begin().key();
        std::string error;
        check(!state->apply(pending->revision, {{id, {{"action", "accept"}, {"content", {{"confirm", true}}}}}}, error),
            "ordinary form approved a prepared operation");
        check(state->apply(pending->revision, {{id, {{"action", "accept"}, {"content", {{"confirm", true}}}}}}, error,
            common_agent_interaction_reply_authority::first_party_user), "trusted prepared review failed");
        check(!state->claim_approval("plan:prepared-step:review", "wrong-fingerprint", error), "wrong fingerprint claimed approval");
        const auto permitted = common_agent_review_operation(state, mode::ask, operation);
        check(permitted.status == status::permitted && permitted.user_approved && permitted.fingerprint == waiting.fingerprint,
            "reviewed operation was not permitted");
        check(permitted.dispatch && permitted.dispatch() && !permitted.dispatch(), "approval dispatched more than once");
        check(common_agent_review_operation(state, mode::ask, operation).status == status::denied,
            "one approval permitted a second side effect");
    }
    {
        auto state = std::make_shared<common_agent_interaction_state>(common_agent_interaction_host_surface::trusted_review);
        state->bind_operation("plan:cancel-before-dispatch");
        const common_agent_prepared_operation operation{"workspace.patch", {{"after", "hash"}}, {{"path", "file.cpp"}}};
        const auto waiting = common_agent_review_operation(state, common_agent_operation_review_mode::ask, operation);
        check(waiting.status == common_agent_operation_review_status::waiting, "cancellation fixture did not wait");
        const auto pending = state->pending(); std::string error;
        check(state->apply(pending->revision, {{pending->requests.begin().key(), {{"action", "accept"}, {"content", {{"confirm", true}}}}}}, error,
            common_agent_interaction_reply_authority::first_party_user), "cancellation fixture review failed");
        const auto approved = common_agent_review_operation(state, common_agent_operation_review_mode::ask, operation);
        check(approved.user_approved && approved.dispatch, "cancellation fixture grant missing");
        state->cancel();
        check(!approved.dispatch(), "cancelled approval dispatched a side effect");
    }
    auto native = std::make_shared<common_agent_interaction_state>();
    const auto args = json{{"title", "Choose target"}, {"message", "Which target should be inspected?"},
        {"schema", question()["answer"]["params"]["requestedSchema"]}}.dump();
    check(!common_agent_request_native_interaction(native, args).ok, "question without assignment accepted");
    native->bind_operation("plan:step");
    check(common_agent_request_native_interaction(native, args).ok, "native question rejected");
    auto native_pending = native->pending();
    check(native_pending && native_pending->origin == common_agent_interaction_origin::native_question, "native origin lost");
    check(common_agent_request_native_interaction(native, args).ok && native->pending()->revision == native_pending->revision,
        "duplicate question recreated input");
    std::string native_error;
    const auto first_request_id = native_pending->requests.begin().key();
    const json first_native_reply = {{first_request_id, {{"action", "accept"}, {"content", {{"target", "a"}}}}}};
    check(native->apply(native_pending->revision, first_native_reply, native_error),
        "native response rejected");
    check(common_agent_request_native_interaction(native, args).ok && !native->pending(), "native response recreated question");
    auto changed = json::parse(args); changed["message"] = "Different question";
    check(!common_agent_request_native_interaction(native, changed.dump()).ok, "changed question reused answer");
    changed = json::parse(args); changed["kind"] = "approval";
    check(!common_agent_request_native_interaction(native, changed.dump()).ok, "model issued policy approval");
    changed = json::parse(args); changed["recommended"] = {{"target", "unknown"}};
    check(!common_agent_request_native_interaction(native, changed.dump()).ok, "invalid recommendation accepted");
    native->bind_operation("plan:next");
    check(common_agent_request_native_interaction(native, args).ok, "second native question rejected");
    native_pending = native->pending();
    const auto second_request_id = native_pending->requests.begin().key();
    check(first_request_id != second_request_id, "native questions reused a response ID");
    check(native->apply(native_pending->revision, first_native_reply, native_error) && native->pending() && !native->ready(),
        "late answer satisfied a different native question");
    check(native->apply(native_pending->revision, {{second_request_id, {{"action", "decline"}, {"content", {{"target", "unsubmitted"}}}}}}, native_error), "native decline rejected");
    const auto declined = common_agent_request_native_interaction(native, args);
    check(declined.ok && json::parse(declined.output)["answer"]["action"] == "decline", "native decline lost");
    const auto native_context = native->native_answers();
    check(native_context.size() == 2 && native_context[0]["answer"]["content"]["target"] == "a", "accepted native input not projected");
    check(!native_context[1]["answer"].contains("content"), "declined form leaked unsubmitted content");
    common_agent_interaction_state external_context;
    check(external_context.require("external", native_pending->requests, "", "", native_error), "external form rejected");
    check(external_context.apply(external_context.pending()->revision, {{external_context.pending()->requests.begin().key(), {{"action", "accept"}, {"content", {{"target", "b"}}}}}}, native_error), "external reply rejected");
    check(external_context.native_answers().empty(), "external form entered native model context");

    common_agent_interaction_state state; std::string error; json accepted;
    check(state.require("operation", question(), "opaque", "", error), "question admission failed");
    const auto pending = state.pending(); check(pending && !state.ready(), "missing pending state");
    check(!state.validate({{"answer", {{"action", "accept"}, {"content", {{"target", "other"}}}}}}, accepted, error), "invalid answer accepted");
    check(!state.validate({{"answer", {{"action", "accept"}, {"content", {{"target", "a"}, {"extra", true}}}}}}, accepted, error), "extra property accepted");
    check(state.validate({{"unknown", {{"action", "accept"}}}}, accepted, error) && accepted.empty(), "unknown keys not ignored");
    const json reply = {{"answer", {{"action", "accept"}, {"content", {{"target", "a"}}}}}};
    check(state.validate(reply, accepted, error) && !state.responses("operation"), "validation mutated state");
    check(!state.apply(pending->revision + 1, accepted, error), "stale revision accepted");
    std::atomic<int> applied{0};
    auto submit = [&] { std::string failure; if (state.apply(pending->revision, reply, failure)) ++applied; };
    std::thread a(submit), b(submit); a.join(); b.join();
    check(applied == 2 && state.ready() && !state.pending(), "duplicate response did not acknowledge idempotently");
    check(state.responses("operation") == reply, "accepted response not retained");
    check(!state.require("operation", question(), "different", "", error), "identity reuse accepted");
    check(state.require("next", question(), "", "remote", error), "second exchange failed");
    auto next = state.pending();
    check(state.apply(next->revision, {{"answer", {{"action", "decline"}}}}, error), "decline failed");
    check(state.responses("next")->at("answer").at("action") == "decline", "decline lost");
    check(state.require("last", question(), "", "", error), "third exchange failed");
    state.cancel();
    check(!state.pending() && !state.ready() && !state.responses("last"), "cancelled interaction remained runnable");
    check(state.apply(0, reply, error) && !state.responses("last"), "late response changed cancelled state");
    common_agent_interaction_state partial;
    auto pair = question(); const auto extra_question = pair["answer"]; pair["second"] = extra_question;
    check(partial.require("pair", pair, "", "", error), "partial exchange admission failed");
    const auto first_revision = partial.pending()->revision;
    check(partial.apply(first_revision, reply, error), "partial response failed");
    const auto remaining = partial.pending();
    check(remaining && remaining->requests.size() == 1 && remaining->requests.contains("second") &&
        remaining->revision > first_revision && !partial.responses("pair"), "partial response lost outstanding question");
    check(partial.apply(first_revision, reply, error), "answered duplicate was not ignored");
    const json second = {{"second", {{"action", "accept"}, {"content", {{"target", "b"}}}}}};
    check(!partial.apply(first_revision, second, error), "stale unanswered response was applied");
    check(partial.apply(remaining->revision, second, error) && partial.ready(), "remaining response did not complete exchange");
    std::cout << "Interaction validation, revisions, duplicate replies and cancellation passed\n";
}
