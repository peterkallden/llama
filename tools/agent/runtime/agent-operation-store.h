#pragma once

#include "../host/agent-caller-policy.h"
#include <nlohmann/json.hpp>
using agent_operation_json = nlohmann::ordered_json;
#include "agent/data-store.h"
#include "agent/interaction.h"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// Shared durable operation ownership. MCP/REST are projections of these records;
// this is the existing task lane and storage schema, not another executor/store.
enum class agent_operation_status { working, input_required, completed, failed, cancelled };
const char * agent_operation_status_name(agent_operation_status status);
std::string agent_new_operation_id();

struct agent_operation_snapshot {
    std::string task_id;
    agent_operation_status status = agent_operation_status::working;
    std::string status_message;
    std::string created_at;
    std::string last_updated_at;
    uint64_t ttl_ms = 60000;
    uint64_t poll_interval_ms = 250;
    agent_operation_json result;
    agent_operation_json protocol_error;
    agent_operation_json input_requests = agent_operation_json::object();
    agent_operation_json accepted_inputs = agent_operation_json::object();
    uint64_t interaction_revision = 0;
    std::string accepted_review_fingerprint;
    common_agent_interaction_reply_authority accepted_input_authority = common_agent_interaction_reply_authority::client;
    common_agent_interaction_origin interaction_origin = common_agent_interaction_origin::external;
    agent_caller_policy owner;
    std::string tool_name;
    std::string request_fingerprint;
    std::string request_id;
    std::string turn_id;
    std::string session_id;
    int64_t created_ms = 0;
    int64_t updated_ms = 0;
    bool cancellation_requested = false;
};

struct agent_operation_completion {
    agent_operation_json result;
    agent_operation_json protocol_error;
    bool cancelled = false;
};
// Observation and cooperative control of an existing operation, never an executor.
struct agent_operation_observer {
    std::function<bool(bool &, agent_operation_completion &, std::string &)> poll;
    std::function<bool(std::string &)> cancel;
    std::shared_ptr<common_agent_interaction_state> interaction;
    // Invoked only after input acceptance was durably recorded. Current policy
    // must narrow the original execution authority, never widen it.
    std::function<bool(const agent_caller_policy &, std::string &)> resume;
};

class agent_operation_store {
public:
    using work = std::function<agent_operation_json()>;
    using admission = std::function<bool(std::string &)>;
    using submit = std::function<bool(admission, agent_operation_observer &, std::string &)>;
    using clock = std::function<int64_t()>;

    // One daemon owns a durable task lane. Recovery interrupts resident work; it never replays it.
    agent_operation_store(uint64_t default_ttl_ms, uint64_t default_poll_interval_ms,
        common_agent_data_store * storage = nullptr, clock now = {}, bool monitor = true);
    ~agent_operation_store();
    bool durable() const { return storage_ != nullptr; }
    bool create_external(const agent_caller_policy & owner, const std::string & tool,
        const std::string & request_id, const std::string & turn_id, submit submit_operation,
        agent_operation_snapshot & snapshot, std::string & error, uint64_t ttl_ms = 0, std::string request_fingerprint = {}, std::string session_id = {});
    // Legacy compatibility only. Agent tasks use create_external and the existing dispatcher.
    std::string create(work operation, uint64_t requested_ttl_ms,
        agent_caller_policy owner = {}, std::string tool = {});
    bool get(const std::string &, agent_operation_snapshot &, const agent_caller_policy * = nullptr) const;
    bool wait_result(const std::string &, agent_operation_snapshot &, const agent_caller_policy * = nullptr);
    bool cancel(const std::string &, const agent_caller_policy * = nullptr);
    std::vector<agent_operation_snapshot> list(const agent_caller_policy * = nullptr) const;
    bool update(const std::string &, const agent_operation_json &, const agent_caller_policy &, std::string &,
        common_agent_interaction_reply_authority = common_agent_interaction_reply_authority::client);
    void refresh();

private:
    struct entry {
        agent_operation_snapshot snapshot;
        agent_operation_observer operation;
        std::thread worker;
        uint64_t revision = 0;
        size_t payload_bytes = 0;
    };
    std::shared_ptr<entry> prepare(const agent_caller_policy &, const std::string &, uint64_t);
    bool persist(entry &, const agent_operation_snapshot &, std::string &);
    bool admit(const std::shared_ptr<entry> &, std::string &);
    bool visible(const entry &, const agent_caller_policy *, bool check_tool = true) const;
    void finish(const std::shared_ptr<entry> &, const agent_operation_completion &);
    void monitor_loop();
    uint64_t default_ttl_ms_;
    uint64_t default_poll_interval_ms_;
    common_agent_data_store * storage_;
    clock now_;
    mutable std::mutex mutex_;
    std::mutex refresh_mutex_;
    std::condition_variable condition_;
    std::map<std::string, std::shared_ptr<entry>> tasks_;
    size_t payload_bytes_ = 0;
    bool stopping_ = false;
    std::thread monitor_;
};

std::string agent_operation_request_fingerprint(const std::string & method, const std::string & operation, const agent_operation_json &);
