#pragma once

#include <nlohmann/json.hpp>

// Observed activity is not a certificate of project-wide index coverage.
inline nlohmann::ordered_json common_code_index_status(const nlohmann::ordered_json & observed,
        bool complete = false, bool truncated = false) {
    using json = nlohmann::ordered_json;
    const auto provider = observed.is_object() ? observed : json::object();
    std::string state = "unknown", action = "supplement_with_source_search";
    const auto session = provider.value("session", std::string{});
    const auto activity = provider.value("index_activity", std::string{});
    bool retry = false;
    if (provider.contains("error") && !provider["error"].is_null()) {
        state = "unavailable"; action = "inspect_provider";
    } else if (provider.value("compile_commands_may_be_stale", false) ||
            (provider.contains("file_watcher") && provider["file_watcher"].is_object() && provider["file_watcher"].value("needs_reconciliation", false))) {
        state = "needs_refresh"; action = "inspect_then_refresh";
    } else if (session == "starting") {
        state = "starting"; action = "retry_later"; retry = true;
    } else if (session == "not_running") {
        state = "not_started"; action = "semantic_query";
    } else if (activity == "started" || activity == "active") {
        state = "indexing"; action = "retry_later"; retry = true;
    } else if (activity == "ended") {
        state = "idle";
    }
    const auto coverage = provider.value("index_coverage", std::string("unknown"));
    return {{"state", state}, {"coverage", coverage},
        {"result_may_be_incomplete", !complete || truncated || coverage != "complete" || state != "idle"},
        {"retry_recommended", retry}, {"recommended_action", action},
        {"observation_may_be_stale", provider.value("observation_may_be_stale", true)}};
}
