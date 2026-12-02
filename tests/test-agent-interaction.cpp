#include "agent/interaction.h"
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
