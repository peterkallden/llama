#include "agent-data-store-cozo.h"
#include <limits>
using json = nlohmann::ordered_json;

bool common_agent_cozo_data_store::load_task_records(std::vector<common_agent_task_row> & rows, std::string & error) {
    std::lock_guard<std::mutex> lock(task_mutex_);
    rows.clear(); std::string raw;
    if (!run("?[id, revision, payload] := *agent_host_tasks[id, revision, payload] :limit 4097", "{}", raw, error)) return false;
    const auto parsed = json::parse(raw, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("rows") || !parsed["rows"].is_array() || parsed["rows"].size() > 4096) {
        error = "host task record count exceeds limit or storage is malformed"; return false;
    }
    size_t bytes = 0;
    for (const auto & row : parsed["rows"]) {
        if (!row.is_array() || row.size() != 3 || !row[0].is_string() || !row[1].is_number_unsigned() || !row[2].is_string()) {
            error = "malformed host task record"; return false;
        }
        auto payload = row[2].get<std::string>();
        if (payload.size() > 4 * 1024 * 1024 || bytes > 64 * 1024 * 1024 - payload.size()) {
            error = "host task payload budget exceeded"; return false;
        }
        bytes += payload.size(); rows.push_back({row[0].get<std::string>(), row[1].get<uint64_t>(), std::move(payload)});
    }
    return true;
}

bool common_agent_cozo_data_store::publish_task_record(const common_agent_task_row & input,
        uint64_t expected, common_agent_task_row & output, std::string & error) {
    std::lock_guard<std::mutex> lock(task_mutex_);
    if (input.id.empty() || input.id.size() > 128 || input.payload.size() > 4 * 1024 * 1024 || expected >= uint64_t(INT64_MAX)) {
        error = "invalid host task record"; return false;
    }
    std::string raw;
    if (!run("?[revision, payload] := *agent_host_tasks[$id, revision, payload]", json{{"id", input.id}}.dump(), raw, error)) return false;
    const auto previous = json::parse(raw, nullptr, false);
    if (!previous.is_object() || !previous.contains("rows") || !previous["rows"].is_array()) { error = "invalid host task storage result"; return false; }
    uint64_t actual = 0; std::string old_payload;
    if (!previous["rows"].empty()) {
        actual = previous["rows"][0][0].get<uint64_t>(); old_payload = previous["rows"][0][1].get<std::string>();
    }
    if (actual != expected) { error = "host task revision conflict"; return false; }
    const auto guard = expected == 0
        ? "{ ?[id, revision, payload] <- [[$id, -1, '']] :ensure_not agent_host_tasks { id, revision, payload } }\n"
        : "{ ?[id, revision, payload] <- [[$id, $expected, $old]] :ensure agent_host_tasks { id, revision, payload } }\n";
    const auto script = std::string(guard) + "{ ?[id, revision, payload] <- [[$id, $revision, $payload]] :put agent_host_tasks { id => revision, payload } }";
    if (!run(script, json{{"id", input.id}, {"expected", expected}, {"old", old_payload},
            {"revision", expected + 1}, {"payload", input.payload}}.dump(), raw, error)) return false;
    output = {input.id, expected + 1, input.payload}; return true;
}

bool common_agent_cozo_data_store::erase_task_record(const std::string & id, uint64_t expected, std::string & error) {
    std::lock_guard<std::mutex> lock(task_mutex_);
    std::string raw;
    if (!run("?[payload] := *agent_host_tasks[$id, $revision, payload]", json{{"id", id}, {"revision", expected}}.dump(), raw, error)) return false;
    const auto parsed = json::parse(raw, nullptr, false);
    if (!parsed.is_object() || !parsed.contains("rows") || parsed["rows"].empty()) { error = "host task revision conflict"; return false; }
    return run("{ ?[id, revision, payload] <- [[$id, $revision, $payload]] :ensure agent_host_tasks { id, revision, payload } }\n"
        "{ ?[id] <- [[$id]] :rm agent_host_tasks { id } }",
        json{{"id", id}, {"revision", expected}, {"payload", parsed["rows"][0][0]}}.dump(), raw, error);
}
