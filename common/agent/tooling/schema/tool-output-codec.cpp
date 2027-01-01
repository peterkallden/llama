#include "tool-dsl-value.h"
#include "tool-flat-dsl.h"
#include "agent/tooling/schema/tool-output-codec.h"

#include "agent/tooling/schema/tool-schema-compact.h"
#include "agent/dataset/dataset-contract.h"
#include "plan/plan-model-limits.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <variant>

using json = nlohmann::ordered_json;

namespace {
using namespace agent_tool_dsl_detail;

bool compact_value_schema(const json & schema, std::string & reason, size_t depth = 0) {
    if (!schema.is_object()) {
        reason = "schema value is not an object";
        return false;
    }
    if (depth >= 12) {
        reason = "schema nesting exceeds the supported compact DSL depth";
        return false;
    }
    if (schema.contains("enum")) {
        if (!schema["enum"].is_array() || schema["enum"].empty()) {
            reason = "enum is not a non-empty array";
            return false;
        }
        for (const auto & value : schema["enum"]) {
            if (!value.is_string() && !value.is_boolean() && !value.is_number()) {
                reason = "enum contains a non-scalar value";
                return false;
            }
        }
        return true;
    }
    const auto type = schema.value("type", std::string{});
    if (type == "string" || type == "integer" || type == "number" || type == "boolean" || type == "null") return true;
    if (type == "array") {
        if (!schema.contains("items")) {
            reason = "array schema has no items definition";
            return false;
        }
        return compact_value_schema(schema["items"], reason, depth + 1);
    }
    if (type == "object") {
        const auto properties = schema.value("properties", json::object());
        if (!properties.is_object()) {
            reason = "object schema properties are invalid";
            return false;
        }
        for (const auto & property : properties.items()) {
            if (property.key().empty() || property.key().find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") != std::string::npos) {
                reason = "object schema property name is not an identifier: " + property.key();
                return false;
            }
            if (!compact_value_schema(property.value(), reason, depth + 1)) return false;
        }
        return true;
    }
    reason = type.empty() ? "schema value has no supported type" : "unsupported compact DSL type: " + type;
    return false;
}

} // namespace

const char * common_agent_tool_output_format_name(common_agent_tool_output_format format) {
    switch (format) {
        case common_agent_tool_output_format::native: return "json";
        case common_agent_tool_output_format::jsonl: return "jsonl";
        case common_agent_tool_output_format::compact_dsl: return "dsl";
    }
    return "json";
}

bool common_parse_agent_tool_output_format(
        const std::string & value,
        common_agent_tool_output_format & format,
        std::string & error) {
    if (value == "json" || value == "native") format = common_agent_tool_output_format::native;
    else if (value == "jsonl") format = common_agent_tool_output_format::jsonl;
    else if (value == "dsl" || value == "compact_dsl") format = common_agent_tool_output_format::compact_dsl;
    else {
        error = "unsupported model tool output format: " + value;
        return false;
    }
    error.clear();
    return true;
}

bool common_compact_dsl_schema_supported(const std::string & schema_json, std::string & reason) {
    reason.clear();
    const auto schema = json::parse(schema_json, nullptr, false);
    if (schema.is_discarded() || !schema.is_object() || schema.value("type", std::string{}) != "object") {
        reason = "compact DSL requires an object input schema";
        return false;
    }
    const auto properties = schema.value("properties", json::object());
    if (!properties.is_object()) {
        reason = "compact DSL requires object properties";
        return false;
    }
    std::set<std::string> directives;
    for (const auto & item : properties.items()) {
        if (item.key().empty()) {
            reason = "compact DSL property name is empty";
            return false;
        }
        for (const char character : item.key()) {
            if (!identifier_char(character)) {
                reason = "compact DSL property name is not an identifier: " + item.key();
                return false;
            }
        }
        if (!compact_value_schema(item.value(), reason)) return false;
        if (item.value().is_object() && item.value().contains("x-agent-flat")) {
            const auto & property = item.value();
            const auto & annotation = property["x-agent-flat"];
            const auto item_schema = property.value("items", json::object());
            const auto item_properties = item_schema.value("properties", json::object());
            const auto directive = annotation.is_object() && annotation.contains("directive") && annotation["directive"].is_string()
                ? annotation["directive"].get<std::string>() : std::string{};
            if (property.value("type", std::string{}) != "array" || !annotation.is_object() ||
                    directive.empty() || !std::all_of(directive.begin(), directive.end(), identifier_char) ||
                    (properties.contains(directive) && directive != item.key()) || !directives.insert(directive).second ||
                    !annotation.contains("positional") || !annotation["positional"].is_array() ||
                    annotation["positional"].empty() || !item_schema.is_object() ||
                    item_schema.value("type", std::string{}) != "object" || !item_properties.is_object()) {
                reason = "flat DSL directive annotation needs a unique identifier, object array and positional slots: " + item.key();
                return false;
            }
            std::set<std::string> slots;
            for (const auto & slot : annotation["positional"]) {
                if (!slot.is_string() || !item_properties.contains(slot.get<std::string>()) ||
                        !slots.insert(slot.get<std::string>()).second) {
                    reason = "flat DSL positional slot is unknown or repeated: " + item.key();
                    return false;
                }
            }
        }
    }
    return true;
}

bool common_parse_model_tool_call(
        common_agent_tool_output_format format,
        const std::string & text,
        common_agent_tool_call & call,
        std::string & error) {
    call = {};
    if (format == common_agent_tool_output_format::compact_dsl) {
        return parse_compact(text, call, error);
    }
    if (format != common_agent_tool_output_format::jsonl) {
        error = "native tool output must be parsed by the chat-template parser";
        return false;
    }
    const std::string line = trim(text);
    if (line.empty() || line.find('\n') != std::string::npos || line.find('\r') != std::string::npos) {
        error = "model JSONL tool output must be exactly one non-empty line";
        return false;
    }
    const auto value = json::parse(line, nullptr, false);
    if (value.is_discarded() || !value.is_object() || !value.contains("tool") ||
            !value["tool"].is_string() || !value.contains("arguments") ||
            !value["arguments"].is_object()) {
        error = "model JSONL tool output requires string tool and object arguments";
        return false;
    }
    call.name = value["tool"].get<std::string>();
    call.arguments_json = value["arguments"].dump();
    if (call.name.empty()) {
        error = "model JSONL tool output has an empty tool name";
        return false;
    }
    error.clear();
    return true;
}

bool common_parse_model_tool_call(
        common_agent_tool_output_format format,
        const std::string & text,
        const std::vector<common_chat_tool> & tools,
        common_agent_tool_call & call,
        std::string & error) {
    if (format == common_agent_tool_output_format::compact_dsl) {
        return parse_flat_compact(text, tools, call, error);
    }
    return common_parse_model_tool_call(format, text, call, error);
}

bool common_parse_compact_dsl_plan(
        const std::string & text,
        std::string & proposal_json,
        std::string & error) {
    return common_parse_compact_dsl_plan(text, {}, proposal_json, error);
}

bool common_parse_compact_dsl_plan(
        const std::string & text,
        const std::vector<common_chat_tool> & tools,
        std::string & proposal_json,
        std::string & error,
        bool allow_reasoning) {
    proposal_json.clear();
    error.clear();
    std::vector<std::string> lines;
    std::istringstream input(text);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = trim(line);
        if (!line.empty()) lines.push_back(std::move(line));
    }
    if (lines.size() < 2) {
        error = "compact DSL plan requires a goal and between one and six steps";
        return false;
    }
    const std::string header = lines.front();
    if (header.rfind("plan", 0) != 0 || (header.size() > 4 && !std::isspace(static_cast<unsigned char>(header[4])))) {
        error = "compact DSL plan must start with `plan goal=\"...\"`";
        return false;
    }
    size_t header_position = 4;
    while (header_position < header.size() && std::isspace(static_cast<unsigned char>(header[header_position]))) ++header_position;
    std::string goal_key;
    if (!parse_identifier(header, header_position, goal_key) || goal_key != "goal") {
        error = "compact DSL plan header requires a goal field";
        return false;
    }
    while (header_position < header.size() && std::isspace(static_cast<unsigned char>(header[header_position]))) ++header_position;
    if (header_position >= header.size() || header[header_position++] != '=') {
        error = "compact DSL plan goal must use goal=\"...\"";
        return false;
    }
    while (header_position < header.size() && std::isspace(static_cast<unsigned char>(header[header_position]))) ++header_position;
    json goal_value;
    if (!parse_value(header, header_position, goal_value, error) || !goal_value.is_string()) {
        if (error.empty()) error = "compact DSL plan goal must be a quoted string";
        return false;
    }
    while (header_position < header.size() && std::isspace(static_cast<unsigned char>(header[header_position]))) ++header_position;
    if (header_position != header.size() || goal_value.get<std::string>().empty() || goal_value.get<std::string>().size() > common_plan_model_goal_max_chars) {
        error = "compact DSL plan goal is empty, too long, or followed by extra content";
        return false;
    }

    std::vector<std::string> step_blocks;
    for (size_t index = 1; index < lines.size(); ++index) {
        if (lines[index].rfind("step ", 0) == 0) {
            step_blocks.push_back(lines[index]);
        } else if (step_blocks.empty()) {
            error = "compact DSL plan argument lines must follow a step";
            return false;
        } else {
            step_blocks.back() += "\n" + lines[index];
        }
    }
    if (step_blocks.empty() || step_blocks.size() > 6) {
        error = "compact DSL plan requires between one and six steps";
        return false;
    }

    json steps = json::array();
    std::set<std::string> aliases;
    for (const auto & step_line : step_blocks) {
        if (step_line.rfind("step ", 0) != 0) {
            error = "compact DSL plan step must start with `step`";
            return false;
        }
        // `step | open! ...` has its separator beginning at offset 4; an
        // optional `as=alias` may move it farther right. Searching from 5
        // accidentally rejected the documented no-alias form.
        const size_t separator = step_line.find(" | ", 4);
        if (separator == std::string::npos) {
            error = "compact DSL plan step requires ` | open! TOOL ...`";
            return false;
        }
        const std::string metadata = separator == 4
            ? std::string()
            : step_line.substr(5, separator - 5);
        std::string alias;
        std::string repair;
        size_t meta_position = 0;
        while (meta_position < metadata.size()) {
            while (meta_position < metadata.size() && std::isspace(static_cast<unsigned char>(metadata[meta_position]))) ++meta_position;
            if (meta_position >= metadata.size()) break;
            std::string key;
            std::string value;
            if (!parse_identifier(metadata, meta_position, key) || (key != "as" && key != "repair")) {
                error = "compact DSL plan step metadata supports `as=alias` and `repair=host_handle`";
                return false;
            }
            while (meta_position < metadata.size() && std::isspace(static_cast<unsigned char>(metadata[meta_position]))) ++meta_position;
            if (meta_position >= metadata.size() || metadata[meta_position++] != '=') {
                error = "compact DSL plan metadata requires key=value";
                return false;
            }
            auto & destination=key=="as"?alias:repair;
            if (!parse_identifier(metadata, meta_position, value) || value == "previous" || value.size() > 64 || !destination.empty()) {
                error = "compact DSL plan alias is invalid, reserved, or repeated";
                return false;
            }
            destination = std::move(value);
        }
        if (!alias.empty() && !aliases.insert(alias).second) {
            error = "compact DSL plan repeats alias: " + alias;
            return false;
        }
        const std::string call_text = step_line.substr(separator + 3);
        if (allow_reasoning && call_text.rfind("reason\n",0)==0) {
            error = "a reasoning plan step must be the bare line `step | reason`; summary and next_action are execution outputs, not planning fields";
            return false;
        }
        if (allow_reasoning && call_text == "reason") {
            if (!repair.empty()) {
                error = "a reasoning step cannot repair a tool operation";
                return false;
            }
            json step = {{"mode", "reasoning"}};
            if (!alias.empty()) step["as"] = alias;
            steps.push_back(std::move(step));
            continue;
        }
        common_agent_tool_call call;
        const bool parsed_call = tools.empty()
            ? parse_compact(call_text, call, error)
            : parse_flat_compact(call_text, tools, call, error);
        if (!parsed_call) return false;
        json step = {{"tool", call.name}, {"args", json::parse(call.arguments_json)}};
        if (!alias.empty()) step["as"] = alias;
        if (!repair.empty()) step["repair"] = repair;
        steps.push_back(std::move(step));
    }
    proposal_json = json{{"goal", goal_value}, {"steps", std::move(steps)}}.dump();
    return true;
}

bool common_normalize_comma_separated_string(
        const std::string & value,
        std::string & normalized,
        std::string & error) {
    error.clear();
    normalized.clear();
    size_t start = 0;
    while (start <= value.size()) {
        const size_t separator = value.find(',', start);
        const std::string item = trim(value.substr(
            start, separator == std::string::npos ? std::string::npos : separator - start));
        if (item.empty()) {
            error = "comma-separated string contains an empty item";
            normalized.clear();
            return false;
        }
        if (!normalized.empty()) normalized.push_back(',');
        normalized += item;
        if (separator == std::string::npos) break;
        start = separator + 1;
    }
    return true;
}

std::string common_render_model_tool_output_instructions(
        common_agent_tool_output_format format,
        const std::vector<common_chat_tool> & tools,
        std::vector<std::string> * unsupported_names,
        std::string & error) {
    error.clear();
    if (unsupported_names != nullptr) unsupported_names->clear();
    if (format == common_agent_tool_output_format::native) return {};
    std::ostringstream out;
    out << "Tool execution is required. Emit exactly one tool call and no explanation.\n";
    if (format == common_agent_tool_output_format::jsonl) {
        out << "Use one JSON line: {\"tool\":\"TOOL_NAME\",\"arguments\":{...}}.\n";
    } else {
        out << "Use flat DSL: first write `open! TOOL_NAME`, then one `field: value` per line.\n"
            << "For scalar array fields, use either comma-separated values such as `columns: region, amount` or a bracketed list such as `columns: [region, amount]`; repeating the field on separate lines is also accepted. Quote scalar strings containing commas, for example `select: \"id, display_name\"`.\n"
            << "For nested values without a declared directive, use paths such as `operations[0].column: amount`. For annotated directives, use the listed positional slots by default; named `slot=value` entries are also accepted. Quote strings containing spaces. Omit unset fields; never use an empty value. Do not write nested object literals.\n";
    }
    out << "Available model-facing tools:\n";
    size_t rendered = 0;
    for (const auto & tool : tools) {
        std::string reason;
        if (format == common_agent_tool_output_format::compact_dsl &&
                !common_compact_dsl_schema_supported(tool.parameters, reason)) {
            if (unsupported_names != nullptr) unsupported_names->push_back(tool.name);
            continue;
        }
        std::string compact_error;
        const auto description = common_render_compact_tool_description(
            tool.name, tool.description, tool.parameters, tool.result_schema, compact_error);
        if (!compact_error.empty()) {
            error = compact_error;
            return {};
        }
        out << "- " << description << "\n";
        ++rendered;
    }
    if (rendered == 0) {
        error = "model tool output format has no representable tools";
        return {};
    }
    return out.str();
}

bool common_prepare_model_tool_output(
        common_agent_tool_output_format format,
        std::vector<common_chat_msg> & messages,
        std::vector<common_chat_tool> & tools,
        common_chat_tool_choice & tool_choice,
        std::string & error) {
    error.clear();
    if (format == common_agent_tool_output_format::native || tools.empty()) return true;
    std::vector<std::string> unsupported;
    const auto instructions = common_render_model_tool_output_instructions(format, tools, &unsupported, error);
    if (instructions.empty() || !error.empty()) return false;
    common_chat_msg instruction;
    instruction.role = "system";
    instruction.content = instructions;
    messages.insert(messages.begin(), instruction);
    tools.clear();
    tool_choice = COMMON_CHAT_TOOL_CHOICE_NONE;
    return true;
}
