#include "interaction.h"
#include <set>
#include <algorithm>
#include "agent/tooling/contracts/schema-contract.h"

using json = nlohmann::ordered_json;
namespace {
bool valid_requests(const json & requests) {
    if (!requests.is_object() || requests.empty() || requests.size() > 16 || requests.dump().size() > 65536) return false;
    for (auto it = requests.begin(); it != requests.end(); ++it) {
        if (it.key().empty() || it.key().size() > 256 || !it.value().is_object() ||
                it.value().value("method", json()) != "elicitation/create") return false;
        const auto params = it.value().value("params", json());
        if (!params.is_object() || params.value("mode", json("form")) != "form" ||
                !params.contains("message") || !params["message"].is_string() || params["message"].get_ref<const std::string &>().size() > 8192 ||
                !params.contains("requestedSchema") || !params["requestedSchema"].is_object()) return false;
        const auto & schema = params["requestedSchema"];
        if (schema.value("type", json()) != "object" || !schema.contains("properties") || !schema["properties"].is_object() || schema["properties"].size() > 32) return false;
        for (const auto & field : schema["properties"]) {
            if (!field.is_object()) return false;
            const auto type = field.value("type", json());
            if (type == "array") {
                if (!field.contains("items") || !field["items"].is_object() ||
                        field["items"].value("type", json()) != "string" ||
                        !field["items"].contains("enum") || !field["items"]["enum"].is_array() ||
                        field["items"]["enum"].empty()) return false;
            } else if (type != "string" && type != "number" && type != "integer" && type != "boolean") return false;
        }
    }
    return true;
}
}
bool common_agent_interaction_state::require(const std::string & key, const json & requests,
        const std::string & state, const std::string & task_id, std::string & error, common_agent_interaction_origin origin) {
    if (origin == common_agent_interaction_origin::policy_approval && !supports_host_review()) {
        error = "Operation approval requires a trusted host review surface"; return false;
    }
    if (key.empty() || key.size() > 512 || state.size() > 65536 || task_id.size() > 1024 || !valid_requests(requests)) {
        error = "Invalid or unsupported form interaction"; return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (cancelled_) { error = "Interaction cancelled or assignment interaction budget exhausted"; return false; }
    auto found = entries_.find(key);
    if (found != entries_.end()) {
        const auto & old = found->second.request;
        if (old.requests != requests || old.request_state != state || old.remote_task_id != task_id || old.origin != origin) {
            error = "Interaction identity was reused with different content"; return false;
        }
        error.clear(); return true;
    }
    if (entries_.size() >= 32) { error = "Assignment interaction budget exhausted"; return false; }
    if (!active_key_.empty()) { error = "Another interaction is already outstanding"; return false; }
    common_agent_pending_interaction request{key, requests, state, task_id, ++revision_, origin};
    entries_.emplace(key, entry{std::move(request), json::object()}); active_key_ = key;
    error.clear(); return true;
}
std::optional<common_agent_pending_interaction> common_agent_interaction_state::pending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (cancelled_ || active_key_.empty()) return {};
    auto result = entries_.at(active_key_).request;
    for (const auto & item : entries_.at(active_key_).responses.items()) result.requests.erase(item.key());
    return result.requests.empty() ? std::nullopt : std::optional<common_agent_pending_interaction>(result);
}
bool common_agent_interaction_state::validate(const json & responses, json & accepted, std::string & error,
        common_agent_interaction_reply_authority authority) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return validate_locked(responses, accepted, error, authority);
}
bool common_agent_interaction_state::validate_locked(const json & responses, json & accepted, std::string & error,
        common_agent_interaction_reply_authority authority) const {
    accepted = json::object();
    if (!responses.is_object() || responses.size() > 32 || responses.dump().size() > 65536) { error = "Input responses exceed the interaction contract"; return false; }
    if (cancelled_ || active_key_.empty()) { error.clear(); return true; }
    const auto & entry = entries_.at(active_key_);
    if (entry.request.origin == common_agent_interaction_origin::policy_approval &&
            authority != common_agent_interaction_reply_authority::first_party_user) {
        error = "Operation approval requires authenticated host review"; return false;
    }
    for (auto it = responses.begin(); it != responses.end(); ++it) {
        if (!entry.request.requests.contains(it.key()) || entry.responses.contains(it.key())) continue;
        const auto & reply = it.value();
        if (!reply.is_object() || !reply.contains("action") || !reply["action"].is_string()) { error = "Input response requires an action"; return false; }
        const auto action = reply["action"].get<std::string>();
        if (action != "accept" && action != "decline" && action != "cancel") { error = "Invalid input response action"; return false; }
        json normalized_content;
        if (action == "accept") {
            if (!reply.contains("content") || !reply["content"].is_object()) { error = "Accepted input requires content"; return false; }
            const auto & schema = entry.request.requests[it.key()]["params"]["requestedSchema"];
            for (const auto & property : reply["content"].items()) {
                if (!schema["properties"].contains(property.key())) { error = "Unexpected input property"; return false; }
            }
            std::string normalized;
            if (!common_schema_normalize_and_validate_object(reply["content"].dump(), schema.dump(), normalized, error)) return false;
            normalized_content = json::parse(normalized);
        }
        if (entry.request.origin != common_agent_interaction_origin::external) {
            accepted[it.key()] = {{"action", action}};
            if (action == "accept") accepted[it.key()]["content"] = std::move(normalized_content);
        } else accepted[it.key()] = reply;
    }
    error.clear(); return true;
}
bool common_agent_interaction_state::apply(uint64_t expected, const json & accepted, std::string & error,
        common_agent_interaction_reply_authority authority) {
    std::lock_guard<std::mutex> lock(mutex_);
    json checked;
    if (!validate_locked(accepted, checked, error, authority)) return false;
    if (checked.empty()) { error.clear(); return true; }
    if (cancelled_ || active_key_.empty()) { error.clear(); return checked.empty(); }
    auto & entry = entries_.at(active_key_);
    if (entry.request.revision != expected) { error = "Interaction revision changed"; return false; }
    for (const auto & item : checked.items()) entry.responses[item.key()] = item.value();
    entry.authority = authority;
    entry.request.revision = ++revision_;
    if (entry.responses.size() == entry.request.requests.size()) active_key_.clear();
    error.clear(); return true;
}
std::optional<json> common_agent_interaction_state::responses(const std::string & key) const {
    std::lock_guard<std::mutex> lock(mutex_); const auto found = entries_.find(key);
    if (cancelled_ || found == entries_.end() || found->second.responses.size() != found->second.request.requests.size()) return {};
    return found->second.responses;
}
bool common_agent_interaction_state::claim_approval(const std::string & key, const std::string & fingerprint, std::string & error) {
    std::lock_guard<std::mutex> lock(mutex_); const auto found = entries_.find(key);
    if (!supports_host_review() || cancelled_ || found == entries_.end() || found->second.request.origin != common_agent_interaction_origin::policy_approval ||
            found->second.request.request_state != fingerprint || found->second.authority != common_agent_interaction_reply_authority::first_party_user ||
            found->second.responses.size() != found->second.request.requests.size() || found->second.approval_claimed) {
        error = "Operation approval is missing, changed, cancelled or already claimed"; return false;
    }
    if (found->second.responses.size() != 1) { error = "Operation approval must name one prepared operation"; return false; }
    const auto & reply = found->second.responses.begin().value();
    const auto content = reply.find("content");
    if (reply.value("action", std::string()) != "accept" || content == reply.end() || !content->is_object() ||
            !content->contains("confirm") || !(*content)["confirm"].is_boolean() || !(*content)["confirm"].get<bool>()) {
        error = "Prepared operation was not approved"; return false;
    }
    found->second.approval_claimed = true;
    error.clear(); return true;
}
bool common_agent_interaction_state::commit_approval(const std::string & key, const std::string & fingerprint) {
    std::lock_guard<std::mutex> lock(mutex_); const auto found = entries_.find(key);
    if (!supports_host_review() || cancelled_ || found == entries_.end() || !found->second.approval_claimed ||
            found->second.approval_dispatched || found->second.request.request_state != fingerprint ||
            found->second.request.origin != common_agent_interaction_origin::policy_approval ||
            found->second.authority != common_agent_interaction_reply_authority::first_party_user) return false;
    found->second.approval_dispatched = true; return true;
}
std::optional<common_agent_interaction_reply_authority> common_agent_interaction_state::response_authority(const std::string & key) const {
    std::lock_guard<std::mutex> lock(mutex_); const auto found = entries_.find(key);
    if (cancelled_ || found == entries_.end() || found->second.responses.size() != found->second.request.requests.size()) return {};
    return found->second.authority;
}
std::optional<common_agent_pending_interaction> common_agent_interaction_state::request(const std::string & key) const {
    std::lock_guard<std::mutex> lock(mutex_); const auto found = entries_.find(key);
    if (found == entries_.end()) return {};
    return found->second.request;
}
common_agent_interaction_state::json common_agent_interaction_state::native_answers() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::pair<uint64_t, json>> ordered;
    for (const auto & item : entries_) {
        const auto & entry = item.second;
        if (entry.request.origin != common_agent_interaction_origin::native_question) continue;
        for (const auto & response : entry.responses.items()) {
            if (!entry.request.requests.contains(response.key())) continue;
            ordered.emplace_back(entry.request.revision, json{{"question", entry.request.requests[response.key()]["params"]["message"]},
                {"answer", response.value()}});
        }
    }
    std::sort(ordered.begin(), ordered.end(), [](const auto & a, const auto & b) { return a.first < b.first; });
    auto result = json::array();
    for (auto & item : ordered) result.push_back(std::move(item.second));
    return result;
}

bool common_agent_interaction_state::ready() const { std::lock_guard<std::mutex> lock(mutex_); return !cancelled_ && active_key_.empty() && !entries_.empty(); }
void common_agent_interaction_state::cancel() {
    { std::lock_guard<std::mutex> lock(mutex_); cancelled_ = true; active_key_.clear(); }
    release_resources();
}
void common_agent_interaction_state::release_resources() {
    std::map<std::string, std::shared_ptr<void>> retained;
    std::vector<std::shared_ptr<void>> keep;
    std::shared_ptr<const common_agent_interaction_runtime_checkpoint> runtime;
    { std::lock_guard<std::mutex> lock(mutex_); retained.swap(retained_); keep.swap(keep_alive_);
      if (continuation_) runtime.swap(continuation_->runtime); }
}

void common_agent_interaction_state::checkpoint(common_agent_interaction_continuation continuation) {
    std::lock_guard<std::mutex> lock(mutex_); continuation_ = std::move(continuation);
}
std::optional<common_agent_interaction_continuation> common_agent_interaction_state::continuation() const {
    std::lock_guard<std::mutex> lock(mutex_); return continuation_;
}

void common_agent_interaction_state::retain(const std::string & key, std::shared_ptr<void> value) {
    std::lock_guard<std::mutex> lock(mutex_); if (retained_.size() < 32 || retained_.count(key)) retained_[key] = std::move(value);
}
std::shared_ptr<void> common_agent_interaction_state::retained(const std::string & key) const {
    std::lock_guard<std::mutex> lock(mutex_); const auto it = retained_.find(key); return it == retained_.end() ? nullptr : it->second;
}
bool common_agent_interaction_state::keep_alive(const std::vector<std::shared_ptr<void>> & resources) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto & value : resources) {
        bool found = false; for (const auto & existing : keep_alive_) if (existing == value) found = true;
        if (!found) {
            if (keep_alive_.size() >= 128) return false;
            keep_alive_.push_back(value);
        }
    }
    return true;
}

void common_agent_interaction_state::bind_operation(std::string key) { std::lock_guard<std::mutex> lock(mutex_); operation_ = std::move(key); }
std::string common_agent_interaction_state::operation() const { std::lock_guard<std::mutex> lock(mutex_); return operation_; }

std::optional<std::string> common_agent_input_plan_wait_turn(const common_plan_state & plan) {
    std::set<std::string> resolved;
    for (auto it = plan.observations.rbegin(); it != plan.observations.rend(); ++it) {
        if (it->source == "host_input_resolved") {
            const auto value = json::parse(it->summary, nullptr, false);
            if (value.is_object() && value.contains("question_key") && value["question_key"].is_string())
                resolved.insert(value["question_key"].get<std::string>());
            continue;
        }
        if (it->source != "host_input_wait") continue;
        const auto value = json::parse(it->summary, nullptr, false);
        if (!value.is_object() || !value.contains("step_id") || !value["step_id"].is_string() ||
                !value.contains("turn_id") || !value["turn_id"].is_string()) return std::string{};
        if (value.value("phase", std::string{}) == "research") {
            if (!value.contains("question_key") || !value["question_key"].is_string()) return std::string{};
            if (resolved.count(value["question_key"].get<std::string>())) continue;
            return value["turn_id"].get<std::string>();
        }
        const auto step_id = value["step_id"].get<std::string>();
        bool completed = false;
        for (const auto & step : plan.steps) if (step.id == step_id && step.status == common_plan_step_status::completed) completed = true;
        if (!completed) return value["turn_id"].get<std::string>();
    }
    return {};
}
