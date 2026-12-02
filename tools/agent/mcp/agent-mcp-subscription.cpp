#include "agent-mcp-subscription.h"
#include "agent-mcp-task-dispatch.h"
#include "hash/hash.h"
#include <set>
using json = agent_mcp_json;
namespace {
std::string digest(const json & value) {
    const auto bytes = value.dump();
    if (bytes.size() > 1024 * 1024) return {};
    return hash_sha256_hex(bytes.data(), bytes.size());
}
}
bool agent_mcp_subscription::open(const agent_mcp_request_context & context, const json & message,
        const read & reader, std::string & error) try {
    if (opened_ || !context.modern || !message.contains("id") ||
            (!message["id"].is_string() && !message["id"].is_number_integer())) { error = "Modern subscription requires a request identity"; return false; }
    const auto params = message.value("params", json::object());
    if (!params.contains("notifications") || !params["notifications"].is_object() || params["notifications"].size() > 16) {
        error = "Subscription requires a bounded notification filter"; return false;
    }
    id_ = message["id"]; const auto & filter = params["notifications"];
    if (filter.contains("taskIds") && !agent_mcp_task_capability(context)) { error = "Tasks client capability is required"; return false; }
    std::vector<watch> watches; json accepted = json::object();
    const auto admit = [&](watch item) {
        json initial;
        if (!reader(item.method, item.parameter.empty() ? json::object() : json{{item.parameter, item.value}}, initial, error)) return false;
        item.digest = digest(initial);
        if (item.digest.empty()) { error = "Subscription observation exceeds the byte limit"; return false; }
        watches.push_back(std::move(item)); return true;
    };
    for (const auto & key : {"toolsListChanged", "resourcesListChanged", "promptsListChanged"}) {
        if (!filter.contains(key)) continue;
        if (!filter[key].is_boolean()) { error = "List-change filter must be a boolean"; return false; }
        if (!filter[key].get<bool>()) continue;
        const std::string family = std::string(key) == "toolsListChanged" ? "tools" : std::string(key) == "resourcesListChanged" ? "resources" : "prompts";
        // Unsupported list surfaces are omitted from the acknowledged subset.
        if (admit({family + "/list", "notifications/" + family + "/list_changed", "", "", ""})) accepted[key] = true;
        error.clear();
    }
    for (const auto & key : {"taskIds", "resourceSubscriptions"}) {
        if (!filter.contains(key)) continue;
        if (!filter[key].is_array() || filter[key].size() > 32) { error = "Subscription identity filter exceeds the item limit"; return false; }
        std::set<std::string> values;
        for (const auto & value : filter[key]) {
            if (!value.is_string() || value.get_ref<const std::string &>().empty() || value.get_ref<const std::string &>().size() > 4096) {
                error = "Invalid subscription identity"; return false;
            }
            values.insert(value.get<std::string>());
        }
        auto chosen = json::array();
        for (const auto & value : values) {
            const bool task = std::string(key) == "taskIds";
            if (!admit({task ? "tasks/get" : "resources/read", task ? "notifications/tasks" : "notifications/resources/updated",
                    task ? "taskId" : "uri", value, ""})) return false;
            chosen.push_back(value);
        }
        if (!chosen.empty()) accepted[key] = std::move(chosen);
    }
    watches_ = std::move(watches); accepted_ = std::move(accepted); opened_ = true; error.clear(); return true;
} catch (...) { error = "Invalid subscription filter"; return false; }
json agent_mcp_subscription::metadata() const { return {{"io.modelcontextprotocol/subscriptionId", id_}}; }
json agent_mcp_subscription::acknowledgement() const {
    return {{"jsonrpc", "2.0"}, {"method", "notifications/subscriptions/acknowledged"},
        {"params", {{"_meta", metadata()}, {"notifications", accepted_}}}};
}
json agent_mcp_subscription::completion() const {
    return agent_mcp_make_json_rpc_result(id_, {{"resultType", "complete"}, {"_meta", metadata()}});
}
bool agent_mcp_subscription::poll(const read & reader, const send & send_message, std::string & error) try {
    if (!opened_) { error = "Subscription was not opened"; return false; }
    for (auto & item : watches_) {
        json current;
        if (!reader(item.method, item.parameter.empty() ? json::object() : json{{item.parameter, item.value}}, current, error)) return false;
        const auto hash = digest(current);
        if (hash.empty()) { error = "Subscription observation exceeds the byte limit"; return false; }
        if (hash == item.digest) continue;
        json params = json::object();
        if (item.method == "tasks/get") { params = current; params.erase("resultType"); }
        else if (item.method == "resources/read") params["uri"] = item.value;
        params["_meta"] = metadata();
        if (!send_message({{"jsonrpc", "2.0"}, {"method", item.notification}, {"params", params}})) { error = "Subscription consumer closed"; return false; }
        item.digest = hash;
    }
    error.clear(); return true;
} catch (...) { error = "Subscription reader returned invalid data"; return false; }
