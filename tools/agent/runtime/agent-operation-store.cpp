#include "agent-operation-store.h"
#include <algorithm>
#include "hash/hash.h"
#include <ctime>
#include <iomanip>
#include <random>
#include <sstream>
#include <stdexcept>

namespace {
bool task_active(agent_operation_status s) { return s == agent_operation_status::working || s == agent_operation_status::input_required; }
constexpr uint64_t max_ttl_ms = 24 * 60 * 60 * 1000;
std::string timestamp(int64_t ms) {
    const std::time_t time = ms / 1000; std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    std::ostringstream out; out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ"); return out.str();
}
agent_operation_json encode(const agent_operation_snapshot & s) {
    return {{"schema", 1}, {"taskId", s.task_id}, {"status", agent_operation_status_name(s.status)},
        {"message", s.status_message}, {"created", s.created_ms}, {"updated", s.updated_ms},
        {"ttl", s.ttl_ms}, {"poll", s.poll_interval_ms}, {"result", s.result}, {"error", s.protocol_error},
        {"inputs", s.input_requests}, {"acceptedInputs", s.accepted_inputs}, {"interactionRevision", s.interaction_revision},
        {"interactionOrigin", common_agent_interaction_origin_name(s.interaction_origin)},
        {"acceptedReviewFingerprint", s.accepted_review_fingerprint},
        {"acceptedInputAuthority", s.accepted_input_authority == common_agent_interaction_reply_authority::first_party_user ? "first_party_user" : "client"},
        {"owner", {{"caller", s.owner.caller_id}, {"audience", s.owner.audience},
            {"namespace", s.owner.namespace_id}, {"project", s.owner.project_id}}},
        {"tool", s.tool_name}, {"requestFingerprint", s.request_fingerprint}, {"request", s.request_id}, {"turn", s.turn_id}, {"session", s.session_id}, {"cancel", s.cancellation_requested}};
}
agent_operation_snapshot decode(const common_agent_task_row & row) {
    const auto j = agent_operation_json::parse(row.payload);
    if (j.at("schema") != 1 || j.at("taskId") != row.id || row.revision == 0) throw std::runtime_error("invalid task record identity");
    agent_operation_snapshot s; s.task_id = row.id;
    const auto status = j.at("status").get<std::string>();
    if (status == "working") s.status = agent_operation_status::working;
    else if (status == "input_required") s.status = agent_operation_status::input_required;
    else if (status == "completed") s.status = agent_operation_status::completed;
    else if (status == "failed") s.status = agent_operation_status::failed;
    else if (status == "cancelled") s.status = agent_operation_status::cancelled;
    else throw std::runtime_error("invalid task status");
    s.status_message = j.at("message"); s.created_ms = j.at("created"); s.updated_ms = j.at("updated");
    s.ttl_ms = j.at("ttl"); s.poll_interval_ms = j.at("poll"); s.result = j.at("result"); s.protocol_error = j.at("error");
    s.input_requests = j.value("inputs", agent_operation_json::object());
    s.accepted_inputs = j.value("acceptedInputs", agent_operation_json::object());
    s.interaction_revision = j.value("interactionRevision", uint64_t(0));
    s.accepted_review_fingerprint = j.value("acceptedReviewFingerprint", std::string());
    if (s.accepted_review_fingerprint.size() > 256) throw std::runtime_error("invalid review fingerprint");
    const auto authority = j.value("acceptedInputAuthority", std::string("client"));
    if (authority == "first_party_user") s.accepted_input_authority = common_agent_interaction_reply_authority::first_party_user;
    else if (authority != "client") throw std::runtime_error("invalid input authority");
    const auto origin = j.value("interactionOrigin", std::string("external"));
    if (origin == "native_question") s.interaction_origin = common_agent_interaction_origin::native_question;
    else if (origin == "policy_approval") s.interaction_origin = common_agent_interaction_origin::policy_approval;
    else if (origin != "external") throw std::runtime_error("invalid interaction origin");
    s.owner.caller_id = j.at("owner").at("caller"); s.owner.audience = j.at("owner").at("audience");
    s.owner.namespace_id = j.at("owner").at("namespace"); s.owner.project_id = j.at("owner").at("project");
    s.session_id = j.value("session", "");
    s.request_fingerprint = j.value("requestFingerprint", "");
    s.tool_name = j.at("tool"); s.request_id = j.at("request"); s.turn_id = j.at("turn"); s.cancellation_requested = j.at("cancel");
    if (s.created_ms < 0 || s.updated_ms < s.created_ms || s.created_ms > INT64_MAX - int64_t(max_ttl_ms) ||
            s.ttl_ms == 0 || s.ttl_ms > max_ttl_ms || s.task_id.size() > 128) throw std::runtime_error("invalid task record limits");
    s.created_at = timestamp(s.created_ms); s.last_updated_at = timestamp(s.updated_ms); return s;
}
}
const char * agent_operation_status_name(agent_operation_status status) {
    switch (status) {
        case agent_operation_status::working: return "working";
        case agent_operation_status::input_required: return "input_required";
        case agent_operation_status::completed: return "completed";
        case agent_operation_status::failed: return "failed";
        case agent_operation_status::cancelled: return "cancelled";
    }
    return "failed";
}
std::string agent_new_operation_id() {
    std::random_device random; std::ostringstream out; out << "task-" << std::hex << std::setfill('0');
    for (int i = 0; i < 4; ++i) out << std::setw(8) << uint32_t(random());
    return out.str();
}
agent_operation_store::agent_operation_store(uint64_t ttl, uint64_t interval, common_agent_data_store * storage, clock now, bool monitor)
    : default_ttl_ms_(std::clamp<uint64_t>(ttl, 1, max_ttl_ms)), default_poll_interval_ms_(std::clamp<uint64_t>(interval, 10, 1000)),
      storage_(storage), now_(std::move(now)) {
    if (!now_) now_ = [] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); };
    if (storage_) {
        if (!storage_->supports_task_records()) throw std::runtime_error("durable task storage unavailable");
        std::vector<common_agent_task_row> rows; std::string error;
        if (!storage_->load_task_records(rows, error) || rows.size() > 4096) throw std::runtime_error("task recovery failed: " + error);
        for (const auto & row : rows) {
            auto task = std::make_shared<entry>(); task->snapshot = decode(row); task->revision = row.revision;
            if (row.payload.size() > 64 * 1024 * 1024 - payload_bytes_) throw std::runtime_error("task record byte budget exceeded");
            task->payload_bytes = row.payload.size(); payload_bytes_ += task->payload_bytes;
            if (!tasks_.emplace(row.id, task).second) throw std::runtime_error("duplicate task record");
            if (task_active(task->snapshot.status)) {
                auto interrupted = task->snapshot; interrupted.status = agent_operation_status::failed;
                interrupted.protocol_error = {{"code", -32603}, {"message", "Execution interrupted by daemon restart; not replayed"}};
                interrupted.status_message = "Execution interrupted by daemon restart";
                interrupted.updated_ms = std::max(now_(), interrupted.updated_ms); interrupted.last_updated_at = timestamp(interrupted.updated_ms);
                if (!persist(*task, interrupted, error)) throw std::runtime_error("task recovery persistence failed: " + error);
            }
        }
    }
    if (monitor) monitor_ = std::thread([this] { monitor_loop(); });
}
agent_operation_store::~agent_operation_store() {
    { std::lock_guard<std::mutex> lock(mutex_); stopping_ = true; }
    condition_.notify_all(); if (monitor_.joinable()) monitor_.join();
    for (auto & pair : tasks_) {
        // Stop resident dispatcher work even when its TTL made it invisible.
        if (pair.second->operation.cancel && !pair.second->snapshot.cancellation_requested) {
            try { std::string ignored; pair.second->operation.cancel(ignored); } catch (...) {}
        }
        if (pair.second->operation.interaction) pair.second->operation.interaction->cancel();
        if (pair.second->worker.joinable()) pair.second->worker.join();
    }
}
std::shared_ptr<agent_operation_store::entry> agent_operation_store::prepare(
        const agent_caller_policy & owner, const std::string & tool, uint64_t ttl) {
    auto task = std::make_shared<entry>(); auto & s = task->snapshot;
    s.task_id = agent_new_operation_id(); s.owner = owner; s.tool_name = tool;
    s.created_ms = now_(); s.updated_ms = s.created_ms;
    if (s.created_ms < 0 || s.created_ms > INT64_MAX - int64_t(max_ttl_ms)) throw std::runtime_error("invalid task clock");
    s.created_at = timestamp(s.created_ms); s.last_updated_at = s.created_at;
    s.ttl_ms = ttl == 0 ? default_ttl_ms_ : std::clamp<uint64_t>(ttl, 1, max_ttl_ms);
    s.poll_interval_ms = default_poll_interval_ms_; return task;
}
bool agent_operation_store::persist(entry & task, const agent_operation_snapshot & snapshot, std::string & error) {
    std::string payload;
    try { payload = encode(snapshot).dump(); }
    catch (...) { error = "task result serialization failed"; return false; }
    if (payload.size() > 4 * 1024 * 1024) { error = "task result exceeds storage budget"; return false; }
    if (payload.size() > 64 * 1024 * 1024 - (payload_bytes_ - task.payload_bytes)) {
        error = "task storage byte budget exceeded"; return false;
    }
    if (storage_) {
        common_agent_task_row published;
        if (!storage_->publish_task_record({snapshot.task_id, 0, payload}, task.revision, published, error)) return false;
        task.revision = published.revision;
    } else ++task.revision;
    payload_bytes_ = payload_bytes_ - task.payload_bytes + payload.size(); task.payload_bytes = payload.size();
    task.snapshot = snapshot; return true;
}
bool agent_operation_store::admit(const std::shared_ptr<entry> & task, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto active = std::count_if(tasks_.begin(), tasks_.end(), [](const auto & p) { return task_active(p.second->snapshot.status); });
    if (stopping_ || tasks_.size() >= 4096 || active >= 32) { error = "task admission capacity exceeded"; return false; }
    if (!persist(*task, task->snapshot, error)) return false;
    tasks_.emplace(task->snapshot.task_id, task); return true;
}
bool agent_operation_store::create_external(const agent_caller_policy & owner, const std::string & tool,
        const std::string & request_id, const std::string & turn_id, submit submit_operation,
        agent_operation_snapshot & snapshot, std::string & error, uint64_t ttl, std::string request_fingerprint, std::string session_id) {
    auto task = prepare(owner, tool, ttl); task->snapshot.request_id = request_id; task->snapshot.turn_id = turn_id;
    task->snapshot.request_fingerprint = std::move(request_fingerprint);
    task->snapshot.session_id = std::move(session_id);
    agent_operation_observer operation;
    if (!submit_operation([this, task](std::string & e) { return admit(task, e); }, operation, error)) return false;
    if (!operation.poll) { error = "submitted task has no observation callback"; finish(task, {{}, {{"code", -32603}, {"message", error}}, false}); return false; }
    std::function<bool(std::string &)> cancel_operation;
    { std::lock_guard<std::mutex> lock(mutex_);
      if (!tasks_.count(task->snapshot.task_id) || task->revision == 0) { error = "operation was not admitted"; return false; }
      task->operation = std::move(operation); snapshot = task->snapshot;
      if (snapshot.cancellation_requested) cancel_operation = task->operation.cancel; }
    // Legacy listing can expose the durable record before its observer is attached.
    if (cancel_operation) { std::string ignored; cancel_operation(ignored); }
    condition_.notify_all(); return true;
}
std::string agent_operation_store::create(work operation, uint64_t ttl, agent_caller_policy owner, std::string tool) {
    auto task = prepare(owner, tool, ttl); std::string error;
    if (!admit(task, error)) return {};
    // Preserve the legacy generic-tool execution path; new agent tasks never use this worker.
    std::lock_guard<std::mutex> assigning(mutex_);
    task->worker = std::thread([this, task, operation = std::move(operation)] {
        agent_operation_completion completion;
        try { completion.result = operation(); }
        catch (...) { completion.protocol_error = {{"code", -32603}, {"message", "Task executor failed"}}; }
        // Retry persistence through the common observer, without executing the operation again.
        { std::lock_guard<std::mutex> lock(mutex_);
          task->operation.poll = [completion](bool & ready, agent_operation_completion & out, std::string &) { ready = true; out = completion; return true; }; }
        refresh(); condition_.notify_all();
    });
    return task->snapshot.task_id;
}
bool agent_operation_store::visible(const entry & task, const agent_caller_policy * caller, bool check_tool) const {
    const auto & s = task.snapshot;
    if (now_() >= s.created_ms + int64_t(s.ttl_ms)) return false;
    if (!caller) return true;
    if (s.owner.caller_id != caller->caller_id || s.owner.audience != caller->audience ||
            s.owner.namespace_id != caller->namespace_id || s.owner.project_id != caller->project_id) return false;
    return !check_tool || caller->allowed_tools.empty() || s.tool_name.empty() ||
        std::find(caller->allowed_tools.begin(), caller->allowed_tools.end(), s.tool_name) != caller->allowed_tools.end();
}
bool agent_operation_store::get(const std::string & id, agent_operation_snapshot & snapshot, const agent_caller_policy * caller) const {
    std::lock_guard<std::mutex> lock(mutex_); const auto found = tasks_.find(id);
    if (found == tasks_.end() || !visible(*found->second, caller)) return false;
    snapshot = found->second->snapshot; return true;
}
bool agent_operation_store::wait_result(const std::string & id, agent_operation_snapshot & snapshot, const agent_caller_policy * caller) {
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
        const auto found = tasks_.find(id);
        if (stopping_ || found == tasks_.end() || !visible(*found->second, caller)) return false;
        if (!task_active(found->second->snapshot.status)) { snapshot = found->second->snapshot; return true; }
        condition_.wait_for(lock, std::chrono::milliseconds(default_poll_interval_ms_));
    }
}
bool agent_operation_store::cancel(const std::string & id, const agent_caller_policy * caller) {
    refresh(); std::function<bool(std::string &)> cancel_operation;
    std::shared_ptr<common_agent_interaction_state> interaction;
    {
        std::lock_guard<std::mutex> lock(mutex_); const auto found = tasks_.find(id);
        if (found == tasks_.end() || !visible(*found->second, caller, false)) return false;
        auto & task = *found->second;
        if (!task_active(task.snapshot.status)) return true;
        auto requested = task.snapshot; requested.cancellation_requested = true; requested.status_message = "Cancellation requested";
        requested.updated_ms = std::max(now_(), requested.updated_ms); requested.last_updated_at = timestamp(requested.updated_ms);
        std::string error; if (!persist(task, requested, error)) return false;
        cancel_operation = task.operation.cancel;
        if (task.snapshot.status == agent_operation_status::input_required) {
            auto terminal = task.snapshot; terminal.status = agent_operation_status::cancelled;
            terminal.input_requests = agent_operation_json::object();
            if (!persist(task, terminal, error)) return false;
            interaction = task.operation.interaction;
        }
    }
    if (interaction) interaction->cancel();
    if (cancel_operation) { std::string ignored; cancel_operation(ignored); }
    condition_.notify_all(); return true;
}
std::vector<agent_operation_snapshot> agent_operation_store::list(const agent_caller_policy * caller) const {
    std::lock_guard<std::mutex> lock(mutex_); std::vector<agent_operation_snapshot> result;
    for (const auto & pair : tasks_) if (visible(*pair.second, caller)) result.push_back(pair.second->snapshot);
    return result;
}
void agent_operation_store::finish(const std::shared_ptr<entry> & task, const agent_operation_completion & completion) {
    std::unique_lock<std::mutex> lock(mutex_);
    const auto interaction = task->operation.interaction;
    if (!task_active(task->snapshot.status)) return;
    auto next = task->snapshot;
    if (completion.cancelled) next.cancellation_requested = true;
    next.result = completion.result; next.protocol_error = completion.protocol_error;
    next.status = completion.cancelled ? agent_operation_status::cancelled : completion.protocol_error.is_object()
        ? agent_operation_status::failed : agent_operation_status::completed;
    next.updated_ms = std::max(now_(), next.updated_ms); next.last_updated_at = timestamp(next.updated_ms);
    next.status_message = agent_operation_status_name(next.status);
    next.input_requests = agent_operation_json::object();
    bool oversized = false;
    try { oversized = encode(next).dump().size() > 4 * 1024 * 1024; }
    catch (...) { oversized = true; }
    if (oversized || (!completion.cancelled && !completion.protocol_error.is_object() && !completion.result.is_object())) {
        next.result = nullptr; next.status = agent_operation_status::failed; next.status_message = "failed";
        next.protocol_error = {{"code", -32603}, {"message", "Task result exceeds storage budget"}};
    }
    std::string error;
    if (!persist(*task, next, error)) {
        if (error == "task storage byte budget exceeded") {
            next.result = nullptr; next.status = agent_operation_status::failed; next.status_message = "failed";
            next.protocol_error = {{"code", -32603}, {"message", "Task result exceeds host storage budget"}};
            if (persist(*task, next, error)) task->operation = {};
        }
        if (!error.empty()) std::fprintf(stderr, "MCP task completion persistence deferred: %s\n", error.c_str());
    } else task->operation = {};
    const bool terminal = !task_active(task->snapshot.status);
    lock.unlock();
    if (terminal && interaction) interaction->release_resources();
    condition_.notify_all();
}
void agent_operation_store::refresh() {
    std::unique_lock<std::mutex> refreshing(refresh_mutex_, std::try_to_lock); if (!refreshing.owns_lock()) return;
    std::vector<std::shared_ptr<entry>> observed;
    { std::lock_guard<std::mutex> lock(mutex_); if (stopping_) return; for (auto & p : tasks_) observed.push_back(p.second); }
    for (const auto & task : observed) {
        agent_operation_observer operation;
        { std::lock_guard<std::mutex> lock(mutex_);
          if (task_active(task->snapshot.status)) operation = task->operation; }
        bool expired = false;
        { std::lock_guard<std::mutex> lock(mutex_); expired = task_active(task->snapshot.status) && !visible(*task, nullptr); }
        if (expired) {
            finish(task, {{}, {}, true});
            if (operation.cancel) { std::string ignored; operation.cancel(ignored); }
            continue;
        }
        if (operation.poll) {
            bool ready = false; agent_operation_completion completion; std::string error;
            try {
                if (!operation.poll(ready, completion, error)) { ready = true; completion.protocol_error = {{"code", -32603}, {"message", "Task observation failed"}}; }
            } catch (...) { ready = true; completion.protocol_error = {{"code", -32603}, {"message", "Task observation failed"}}; }
            const auto pending = operation.interaction ? operation.interaction->pending() : std::nullopt;
            if (ready && !completion.protocol_error.is_object() && pending) {
                std::lock_guard<std::mutex> lock(mutex_);
                if (task_active(task->snapshot.status) && !task->snapshot.cancellation_requested &&
                        (task->snapshot.status != agent_operation_status::input_required ||
                         task->snapshot.interaction_revision != pending->revision)) {
                    auto waiting = task->snapshot; waiting.status = agent_operation_status::input_required;
                    waiting.interaction_origin = pending->origin; waiting.input_requests = pending->requests; waiting.interaction_revision = pending->revision;
                    waiting.accepted_inputs = agent_operation_json::object();
                    waiting.accepted_input_authority = common_agent_interaction_reply_authority::client;
                    waiting.accepted_review_fingerprint.clear();
                    waiting.updated_ms = std::max(now_(), waiting.updated_ms); waiting.last_updated_at = timestamp(waiting.updated_ms);
                    waiting.status_message = "Waiting for client input";
                    persist(*task, waiting, error);
                }
            } else if (ready) finish(task, completion);
        }
    }
    std::vector<std::shared_ptr<entry>> retired;
    { std::lock_guard<std::mutex> lock(mutex_);
      for (auto it = tasks_.begin(); it != tasks_.end();) {
          auto & task = *it->second;
          if (!task_active(task.snapshot.status) && !visible(task, nullptr) &&
                  !(task.worker.joinable() && task.worker.get_id() == std::this_thread::get_id())) {
              std::string error;
              if (!storage_ || storage_->erase_task_record(it->first, task.revision, error)) { payload_bytes_ -= task.payload_bytes; retired.push_back(it->second); it = tasks_.erase(it); continue; }
          }
          ++it;
      } }
    for (auto & task : retired) if (task->worker.joinable() && task->worker.get_id() != std::this_thread::get_id()) task->worker.join();
}
bool agent_operation_store::update(const std::string & id, const agent_operation_json & replies,
        const agent_caller_policy & policy, std::string & error, common_agent_interaction_reply_authority authority) {
    // Serialize acceptance with observation, but never execute callbacks under the record lock.
    std::unique_lock<std::mutex> refreshing(refresh_mutex_);
    std::shared_ptr<entry> task; agent_operation_observer operation; uint64_t revision = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_); const auto found = tasks_.find(id);
        if (found == tasks_.end() || !visible(*found->second, &policy)) { error = "Task is unavailable"; return false; }
        task = found->second;
        if (task->snapshot.status != agent_operation_status::input_required) { error.clear(); return true; }
        if (task->snapshot.interaction_origin == common_agent_interaction_origin::policy_approval &&
                (authority != common_agent_interaction_reply_authority::first_party_user || !policy.allow_writes)) {
            error = "Caller cannot approve this operation"; return false;
        }
        operation = task->operation; revision = task->snapshot.interaction_revision;
    }
    if (!operation.interaction || !operation.resume) { error = "Task input continuation is unavailable"; return false; }
    agent_operation_json accepted;
    if (!operation.interaction->validate(replies, accepted, error, authority)) return false;
    if (!accepted.empty()) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (task->snapshot.status != agent_operation_status::input_required || task->snapshot.interaction_revision != revision ||
                    task->snapshot.cancellation_requested) { error = "Task input state changed"; return false; }
            auto next = task->snapshot;
            next.accepted_input_authority = authority;
            if (next.interaction_origin == common_agent_interaction_origin::policy_approval && next.input_requests.size() == 1) {
                const auto metadata = next.input_requests.begin().value().at("params").value("_meta", agent_operation_json::object());
                if (metadata.is_object() && metadata.contains("io.llama-agent/interaction") && metadata["io.llama-agent/interaction"].is_object()) {
                    const auto & presentation = metadata["io.llama-agent/interaction"];
                    if (presentation.contains("fingerprint") && !presentation["fingerprint"].is_string()) {
                        error = "Invalid prepared operation fingerprint"; return false;
                    }
                    next.accepted_review_fingerprint = presentation.value("fingerprint", std::string());
                    if (next.accepted_review_fingerprint.size() > 256) { error = "Prepared operation fingerprint exceeds its limit"; return false; }
                }
            }
            for (const auto & item : accepted.items()) next.accepted_inputs[item.key()] = item.value();
            next.updated_ms = std::max(now_(), next.updated_ms); next.last_updated_at = timestamp(next.updated_ms);
            if (!persist(*task, next, error)) return false;
        }
        if (!operation.interaction->apply(revision, accepted, error, authority)) return false;
    } else if (!operation.interaction->ready()) { error.clear(); return true; }
    if (!operation.interaction->ready()) {
        const auto pending = operation.interaction->pending();
        if (!pending) { error = "Task input was cancelled"; return false; }
        std::lock_guard<std::mutex> lock(mutex_); auto next = task->snapshot;
        next.interaction_origin = pending->origin; next.interaction_revision = pending->revision; next.input_requests = pending->requests;
        return persist(*task, next, error);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (task->snapshot.cancellation_requested || !task_active(task->snapshot.status)) { error.clear(); return true; }
        auto next = task->snapshot; next.status = agent_operation_status::working;
        next.input_requests = agent_operation_json::object(); next.status_message = "Resuming after client input";
        if (!persist(*task, next, error)) return false;
    }
    bool resumed = false;
    try { resumed = operation.resume(policy, error); } catch (...) { error = "Task resume failed"; }
    if (!resumed) finish(task, {{}, {{"code", -32603}, {"message", "Task resume failed; not replayed"}}, false});
    condition_.notify_all(); return resumed;
}
void agent_operation_store::monitor_loop() {
    std::unique_lock<std::mutex> lock(mutex_);
    while (!stopping_) {
        condition_.wait_for(lock, std::chrono::milliseconds(default_poll_interval_ms_));
        if (stopping_) break;
        lock.unlock(); refresh(); lock.lock();
    }
}
std::string agent_operation_request_fingerprint(const std::string & method, const std::string & tool, const agent_operation_json & args) {
    const nlohmann::json canonical = agent_operation_json::array({method, tool, args});
    const auto bytes = canonical.dump();
    return hash_sha256_hex(bytes.data(), bytes.size());
}
