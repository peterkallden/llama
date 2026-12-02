#include "agent-mcp-stream.h"
#include <algorithm>
using json = nlohmann::ordered_json;
bool agent_mcp_subscription_observer::consume(const json & message, const std::function<bool(const json &)> & deliver, std::string & error) try {
    if (completed_ || !message.is_object() || message.value("jsonrpc", "") != "2.0") { error = "Invalid subscription message"; return false; }
    if (message.contains("error")) { error = "Subscription request was rejected"; return false; }
    const auto body = message.contains("result") ? message["result"] : message.value("params", json::object());
    if (!body.is_object() || body.value("_meta", json::object()).value("io.modelcontextprotocol/subscriptionId", json()) != id_) {
        error = "Subscription identity mismatch"; return false;
    }
    const auto method = message.value("method", "");
    if (!acknowledged_) {
        if (method != "notifications/subscriptions/acknowledged" || !body.contains("notifications") || !body["notifications"].is_object()) {
            error = "Subscription notification preceded acknowledgement"; return false;
        }
        accepted_ = body["notifications"];
        for (const auto & item : accepted_.items()) {
            if (!requested_.contains(item.key())) { error = "Server acknowledged an unrequested filter"; return false; }
            if (item.value().is_boolean()) {
                if (item.value() != true || requested_[item.key()] != true) { error = "Invalid subscription acknowledgement"; return false; }
            } else if (item.value().is_array() && requested_[item.key()].is_array()) {
                for (const auto & value : item.value())
                    if (std::find(requested_[item.key()].begin(), requested_[item.key()].end(), value) == requested_[item.key()].end()) {
                        error = "Server acknowledged an unrequested identity"; return false;
                    }
            } else { error = "Invalid subscription acknowledgement"; return false; }
        }
        acknowledged_ = true;
    } else if (message.contains("result")) {
        if (message.value("id", json()) != id_ || body.value("resultType", "") != "complete") { error = "Invalid subscription completion"; return false; }
        completed_ = true;
    } else {
        const std::string key = method == "notifications/tasks" ? "taskIds" :
            method == "notifications/resources/updated" ? "resourceSubscriptions" :
            method == "notifications/tools/list_changed" ? "toolsListChanged" :
            method == "notifications/resources/list_changed" ? "resourcesListChanged" :
            method == "notifications/prompts/list_changed" ? "promptsListChanged" : "";
        if (key.empty() || !accepted_.contains(key)) { error = "Unrequested subscription notification"; return false; }
        if (accepted_[key].is_array()) {
            const auto value = body.value(key == "taskIds" ? "taskId" : "uri", json());
            if (std::find(accepted_[key].begin(), accepted_[key].end(), value) == accepted_[key].end()) { error = "Unrequested notification identity"; return false; }
        }
    }
    error.clear(); return deliver(message);
} catch (...) { error = "Invalid subscription message"; return false; }
bool agent_mcp_sse_decoder::feed(const char * bytes, size_t size, size_t maximum,
        const std::function<bool(const json &)> & receive, std::string & error) {
    for (size_t i = 0; i < size; ++i) {
        if (bytes[i] != '\n') {
            line_.push_back(bytes[i]);
            if (line_.size() + data_.size() > maximum) { error = "SSE event exceeds the byte limit"; return false; }
            continue;
        }
        if (!line_.empty() && line_.back() == '\r') line_.pop_back();
        if (line_.empty() && !data_.empty()) {
            auto value = json::parse(data_, nullptr, false); data_.clear();
            if (value.is_discarded()) { error = "SSE event contains invalid JSON"; return false; }
            if (!receive(value)) return false;
        } else if (line_.rfind("data:", 0) == 0) {
            const auto offset = line_.size() > 5 && line_[5] == ' ' ? 6 : 5;
            if (!data_.empty()) data_.push_back('\n');
            data_ += line_.substr(offset);
            if (data_.size() > maximum) { error = "SSE event exceeds the byte limit"; return false; }
        }
        line_.clear();
    }
    return true;
}
