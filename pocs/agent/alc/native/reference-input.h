#pragma once
#include "chat.h"
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace alc {
// Structured source input only. No task labels or expected answers enter here.
inline common_chat_templates_inputs reference_chat_inputs(const nlohmann::json & value) {
    if (!value.is_object()) throw std::runtime_error("reference chat must be an object");
    const std::set<std::string> fields{"messages", "prompt", "tools", "model_tools", "tool_choice", "json_schema", "n_predict"};
    for (auto it = value.begin(); it != value.end(); ++it) {
        if (!fields.count(it.key())) throw std::runtime_error("unsupported reference chat field: " + it.key());
    }
    if (value.contains("messages") == value.contains("prompt")) throw std::runtime_error("reference chat needs messages or prompt, exclusively");
    common_chat_templates_inputs inputs;
    inputs.enable_thinking = false;
    inputs.now = std::chrono::system_clock::time_point{};
    if (value.contains("messages")) {
        if (!value.at("messages").is_array() || value.at("messages").empty()) throw std::runtime_error("reference messages are empty");
        inputs.messages = common_chat_msgs_parse_oaicompat(common_json::parse(value.at("messages").dump()));
    } else {
        const auto text = value.at("prompt").get<std::string>();
        if (text.empty()) throw std::runtime_error("reference prompt is empty");
        inputs.messages = {{"user", text}};
    }
    if (value.contains("tools") && value.contains("model_tools")) throw std::runtime_error("mixed native and verification-only tools");
    if (value.contains("tools")) {
        const auto & tools = value.at("tools");
        if (!tools.is_array() || tools.empty() || tools.size() > 128) throw std::runtime_error("invalid reference tools");
        nlohmann::json normalized = nlohmann::json::array();
        std::set<std::string> names;
        for (const auto & item : tools) {
            auto function = item.value("type", "") == "function" ? item.at("function") : item;
            const auto name = function.at("name").get<std::string>();
            if (name.empty() || !names.insert(name).second) throw std::runtime_error("empty or duplicate reference tool name");
            if (function.contains("parameters") && function.at("parameters").is_string()) {
                function["parameters"] = nlohmann::json::parse(function.at("parameters").get<std::string>());
            }
            normalized.push_back({{"type", "function"}, {"function", function}});
        }
        inputs.tools = common_chat_tools_parse_oaicompat(common_json::parse(normalized.dump()));
        for (size_t i = 0; i < inputs.tools.size(); ++i) {
            const auto & function = normalized[i].at("function");
            if (function.contains("result_schema")) {
                const auto & schema = function.at("result_schema");
                inputs.tools[i].result_schema = schema.is_string() ? schema.get<std::string>() : schema.dump();
                const auto parsed = nlohmann::json::parse(inputs.tools[i].result_schema);
                (void) parsed;
            }
        }
    }
    if (value.contains("tool_choice")) inputs.tool_choice = common_chat_tool_choice_parse_oaicompat(value.at("tool_choice").get<std::string>());
    if (!inputs.tools.empty() && inputs.tool_choice == COMMON_CHAT_TOOL_CHOICE_NONE) throw std::runtime_error("native tools with none tool choice");
    if (value.contains("json_schema")) {
        const auto & schema = value.at("json_schema");
        inputs.json_schema = schema.is_string() ? schema.get<std::string>() : schema.dump();
        const auto parsed = nlohmann::json::parse(inputs.json_schema);
        (void) parsed;
    }
    return inputs;
}
} // namespace alc
