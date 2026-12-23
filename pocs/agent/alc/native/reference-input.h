#pragma once
#include "chat.h"
#include "agent/tooling/schema/tool-output-codec.h"
#include "agent/tooling/bridge/tool-chat-bridge.h"
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace alc {
// Structured source input only. No task labels or expected answers enter here.
inline common_chat_templates_inputs reference_chat_inputs(const nlohmann::json & value, bool prepare_presentation = true) {
    if (!value.is_object()) throw std::runtime_error("reference chat must be an object");
    const std::set<std::string> fields{"messages", "prompt", "tools", "model_tools", "tool_choice", "json_schema", "grammar", "n_predict", "tool_output_format", "tool_presentation_prepared", "tool_schema_source", "response_contract"};
    for (auto it = value.begin(); it != value.end(); ++it) {
        if (!fields.count(it.key())) throw std::runtime_error("unsupported reference chat field: " + it.key());
    }
    if (value.contains("messages") == value.contains("prompt")) throw std::runtime_error("reference chat needs messages or prompt, exclusively");
    common_agent_tool_output_format format = common_agent_tool_output_format::native;
    std::string error;
    if (value.contains("tool_output_format") &&
            !common_parse_agent_tool_output_format(value.at("tool_output_format").get<std::string>(), format, error)) {
        throw std::runtime_error(error);
    }
    const bool grounded=value.value("response_contract",std::string{})=="grounded_draft_dsl";
    const bool imitation=value.value("response_contract",std::string{})=="original_model_imitation";
    if(value.contains("response_contract") && (!(grounded || imitation) || value.contains("tools") || value.contains("model_tools")))
        throw std::runtime_error("unsupported or mixed response contract");
    const bool already_prepared = value.value("tool_presentation_prepared", false);
    if (already_prepared && (format != common_agent_tool_output_format::compact_dsl ||
            !value.contains("messages") || (!grounded && !imitation && !value.contains("model_tools")) || value.contains("tools"))) {
        throw std::runtime_error("prepared DSL needs recorded messages and verification-only model_tools");
    }
    if (format != common_agent_tool_output_format::native && value.contains("model_tools") && !already_prepared) {
        throw std::runtime_error("recorded model_tools require explicit prepared DSL messages; raw contracts use tools");
    }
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
    if (value.contains("tools") || (format != common_agent_tool_output_format::native && value.contains("model_tools"))) {
        const auto & tools = value.at(value.contains("tools") ? "tools" : "model_tools");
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
    if (value.contains("tool_schema_source")) {
        if (value.at("tool_schema_source") != "builtin_catalog" || already_prepared) {
            throw std::runtime_error("unsupported tool-schema source or override of prepared capture");
        }
        static const common_tool_catalog catalog = [] {
            common_tool_catalog result;
            common_tool_bootstrap_result receipt;
            std::string error;
            if (!result.bootstrap("minimal", receipt, error)) throw std::runtime_error(error);
            return result;
        }();
        for (auto & tool : inputs.tools) {
            const auto * definition = catalog.find_definition(tool.name);
            if (!definition || !common_tool_definition_to_chat_tool(*definition, tool, error)) {
                throw std::runtime_error("catalog model projection unavailable: " + tool.name + ": " + error);
            }
        }
    }
    if (value.contains("tool_choice")) inputs.tool_choice = common_chat_tool_choice_parse_oaicompat(value.at("tool_choice").get<std::string>());
    if (format == common_agent_tool_output_format::native && value.contains("tools") && !inputs.tools.empty() && inputs.tool_choice == COMMON_CHAT_TOOL_CHOICE_NONE) throw std::runtime_error("native tools with none tool choice");
    if (value.contains("grammar")) {
        inputs.grammar = value.at("grammar").get<std::string>();
        if (inputs.grammar.size() > 1024U*1024U) throw std::runtime_error("reference grammar exceeds budget");
    }
    if (value.contains("json_schema")) {
        const auto & schema = value.at("json_schema");
        inputs.json_schema = schema.is_string() ? schema.get<std::string>() : schema.dump();
        const auto parsed = nlohmann::json::parse(inputs.json_schema);
        (void) parsed;
    }
    if (prepare_presentation) {
        if (format == common_agent_tool_output_format::compact_dsl && !already_prepared) {
            for (const auto & tool : inputs.tools) {
                if (!common_compact_dsl_schema_supported(tool.parameters, error)) {
                    throw std::runtime_error("incomplete DSL tool presentation: " + tool.name + ": " + error);
                }
            }
        }
        if (format != common_agent_tool_output_format::native && !inputs.tools.empty() && !inputs.json_schema.empty()) {
            throw std::runtime_error("textual tool contract cannot be mixed with JSON response schema");
        }
        if (already_prepared) {
            inputs.tools.clear();
            inputs.tool_choice = COMMON_CHAT_TOOL_CHOICE_NONE;
        } else if (!common_prepare_model_tool_output(format, inputs.messages, inputs.tools, inputs.tool_choice, error)) {
            throw std::runtime_error(error);
        }
    }
    return inputs;
}
} // namespace alc
