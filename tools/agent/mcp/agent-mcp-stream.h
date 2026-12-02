#pragma once
#include <nlohmann/json.hpp>
#include <functional>
#include <string>

// Common client-side ordering and filter enforcement for HTTP and stdio.
class agent_mcp_subscription_observer {
public:
    using json = nlohmann::ordered_json;
    agent_mcp_subscription_observer(json id, json requested) : id_(std::move(id)), requested_(std::move(requested)) {}
    bool consume(const json &, const std::function<bool(const json &)> &, std::string &);
    bool acknowledged() const { return acknowledged_; }
    bool completed() const { return completed_; }
private:
    json id_, requested_, accepted_;
    bool acknowledged_ = false, completed_ = false;
};
class agent_mcp_sse_decoder {
public:
    bool feed(const char *, size_t, size_t max_bytes,
        const std::function<bool(const nlohmann::ordered_json &)> &, std::string &);
private:
    std::string line_, data_;
};
