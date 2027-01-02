#include "tool-flat-dsl.h"
#include "tool-dsl-value.h"
#include "agent/tooling/schema/tool-schema-compact.h"
#include "agent/dataset/dataset-contract.h"

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

namespace agent_tool_dsl_detail {
static bool parse_flat_value(const std::string & source, json & value, std::string & error) {
    const std::string text = trim(source);
    if (text.empty()) {
        error = "flat DSL field value is empty; omit an unset field instead";
        return false;
    }
    if (text.front() == '{') {
        error = "flat DSL does not accept nested objects; use field paths or declared directives";
        return false;
    }
    size_t position = 0;
    if (!parse_value(text, position, value, error)) return false;
    while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
    if (position != text.size()) {
        error = "flat DSL scalar values containing whitespace must be quoted";
        return false;
    }
    return true;
}

static bool parse_flat_scalar_array(const std::string & source, json & value, std::string & error) {
    value = json::array();
    size_t start = 0;
    bool quoted = false;
    bool escaped = false;
    for (size_t i = 0; i <= source.size(); ++i) {
        const char ch = i < source.size() ? source[i] : ',';
        if (i < source.size() && quoted) {
            if (escaped) escaped = false;
            else if (ch == '\\') escaped = true;
            else if (ch == '"') quoted = false;
            continue;
        }
        if (i < source.size() && ch == '"') {
            quoted = true;
            continue;
        }
        if (ch != ',') continue;
        const std::string item_text = trim(source.substr(start, i - start));
        if (item_text.empty()) {
            error = "flat DSL array values must be non-empty";
            return false;
        }
        json item;
        if (!parse_flat_value(item_text, item, error)) return false;
        if (item.is_array() || item.is_object()) {
            error = "flat DSL comma-separated lists accept scalar values only";
            return false;
        }
        value.push_back(std::move(item));
        start = i + 1;
    }
    return true;
}

static const json * find_flat_directive(const json & schema, const std::string & name) {
    if (!schema.is_object() || !schema.contains("properties")) return nullptr;
    const auto & properties = schema["properties"];
    if (!properties.is_object()) return nullptr;
    for (const auto & property : properties.items()) {
        if (!property.value().is_object() || property.value().value("type", std::string{}) != "array" ||
                !property.value().contains("x-agent-flat") || !property.value()["x-agent-flat"].is_object()) continue;
        if (property.value()["x-agent-flat"].value("directive", std::string{}) == name) return &property.value();
    }
    return nullptr;
}

static std::string flat_directive_property_name(const json & schema, const std::string & name) {
    const auto properties = schema.value("properties", json::object());
    if (!properties.is_object()) return {};
    for (const auto & property : properties.items()) {
        if (property.value().is_object() && property.value().contains("x-agent-flat") &&
                property.value()["x-agent-flat"].is_object() &&
                property.value()["x-agent-flat"].value("directive", std::string{}) == name) {
            return property.key();
        }
    }
    return {};
}

static bool parse_flat_directive_value(
        const std::string & source,
        const json & property_schema,
        json & object,
        std::string & error) {
    const auto & annotation = property_schema["x-agent-flat"];
    const auto & item_schema = property_schema["items"];
    const auto item_properties = item_schema.value("properties", json::object());
    if (!item_schema.is_object() || item_schema.value("type", std::string{}) != "object" ||
            !item_properties.is_object()) {
        error = "flat DSL directive annotation requires an object array item schema";
        return false;
    }

    object = json::object();
    const std::string value = trim(source);
    const size_t first_equals = value.find('=');
    const size_t first_space = value.find_first_of(" \t\r\n");
    const bool named = first_equals != std::string::npos &&
        (first_space == std::string::npos || first_equals < first_space) &&
        first_equals > 0 && value.substr(0, first_equals).find_first_not_of(
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") == std::string::npos;
    if (named) {
        size_t position = 0;
        if (!parse_arguments(value, position, false, object, error)) return false;
        while (position < value.size() && std::isspace(static_cast<unsigned char>(value[position]))) ++position;
        if (position != value.size()) {
            error = "flat DSL named directive has trailing content";
            return false;
        }
    } else {
        const auto slots = annotation.value("positional", json::array());
        if (!slots.is_array() || slots.empty()) {
            error = "flat DSL directive has no positional slot declaration; use named slots";
            return false;
        }
        size_t position = 0;
        size_t slot_index = 0;
        while (position < value.size()) {
            while (position < value.size() && std::isspace(static_cast<unsigned char>(value[position]))) ++position;
            if (position >= value.size()) break;
            if (slot_index >= slots.size() || !slots[slot_index].is_string()) {
                error = "flat DSL directive contains more values than declared positional slots";
                return false;
            }
            const auto field = slots[slot_index++].get<std::string>();
            json slot_value;
            if (!parse_value(value, position, slot_value, error)) return false;
            const auto slot_schema = item_properties.value(field, json::object());
            const std::string slot_type = slot_schema.is_object()
                ? slot_schema.value("type", std::string{}) : std::string{};
            if (slot_value.is_object() ||
                    (slot_value.is_array() && slot_type != "array" && !slot_type.empty())) {
                error = "flat DSL directive " + annotation.value("directive", std::string{}) +
                    " slot " + field + " expects " + slot_type + "; use the declared positional or named slots";
                return false;
            }
            object[field] = std::move(slot_value);
        }
        const std::string short_form_operator = annotation.value(
            "two_slot_value_default_operator", std::string{});
        if (!short_form_operator.empty() && object.contains("field") &&
                object.contains("operator") && !object.contains("value") &&
                object["operator"].is_string()) {
            const auto operator_schema = item_properties.value("operator", json::object());
            const auto allowed = operator_schema.value("enum", json::array());
            const bool operator_is_known = allowed.is_array() &&
                std::any_of(allowed.begin(), allowed.end(), [&](const auto & item) {
                    return item.is_string() && item == object["operator"];
                });
            const bool default_is_known = allowed.is_array() &&
                std::any_of(allowed.begin(), allowed.end(), [&](const auto & item) {
                    return item.is_string() && item == short_form_operator;
                });
            // If a two-token field/value form placed its value in the
            // positional operator slot, normalize it only when that token is
            // not an operator declared by the tool's own schema.
            if (!operator_is_known && default_is_known) {
                object["value"] = std::move(object["operator"]);
                object["operator"] = short_form_operator;
            }
        }
    }
    for (const auto & item : object.items()) {
        if (!item_properties.contains(item.key())) {
            error = "flat DSL directive contains an unknown slot: " + item.key();
            return false;
        }
        const auto & slot_schema = item_properties[item.key()];
        const std::string slot_type = slot_schema.is_object()
            ? slot_schema.value("type", std::string{}) : std::string{};
        if (item.value().is_object() || (item.value().is_array() && slot_type != "array" && !slot_type.empty())) {
            error = "flat DSL directive slot does not match its declared scalar/array type";
            return false;
        }
    }
    if (!object.is_object() || object.empty()) {
        error = "flat DSL directive must provide at least one slot";
        return false;
    }
    return true;
}

struct flat_parse_state {
    json arguments = json::object();
    std::set<std::string> bracketed_array_fields;
    std::string previous_condition_directive;
};

static bool append_directive(const std::string & source, const json & directive_schema,
        const json & schema, const std::string & field, flat_parse_state & state, std::string & error) {
    const auto * directive = &directive_schema;
    json item;
    json items = json::array();
    const bool condition_expression = (*directive)["x-agent-flat"].value("condition_expression", false);
    if (parse_flat_directive_value(source, *directive, item, error)) {
        items.push_back(std::move(item));
    } else if (!condition_expression ||
            !common_agent_dataset_parse_condition_expression(source, items, error)) {
        return false;
    }
    error.clear();
    state.previous_condition_directive = condition_expression ? field : std::string{};
    const auto property_name = flat_directive_property_name(schema, field);
    if (property_name.empty()) {
        error = "flat DSL directive has no schema destination: " + field;
        return false;
    }
    if (!state.arguments.contains(property_name)) state.arguments[property_name] = json::array();
    if (!state.arguments[property_name].is_array()) {
        error = "flat DSL directive conflicts with an existing field path: " + field;
        return false;
    }
    const auto allowed = (*directive)["items"].value("properties", json::object())
        .value("operator", json::object()).value("enum", json::array());
    for (auto & predicate : items) {
        if (condition_expression && !allowed.empty() &&
                std::find(allowed.begin(), allowed.end(), predicate.value("operator", std::string{})) == allowed.end()) {
            error = "flat DSL condition operator is outside the declared tool schema";
            return false;
        }
        state.arguments[property_name].push_back(std::move(predicate));
    }
    if (condition_expression && state.arguments[property_name].size() > 16) {
        error = "flat DSL condition list is too large";
        return false;
    }
    return true;
}

bool parse_flat_compact(
        const std::string & input,
        const std::vector<common_chat_tool> & tools,
        common_agent_tool_call & call,
        std::string & error) {
    std::vector<std::string> lines;
    std::istringstream input_stream(input);
    std::string line;
    while (std::getline(input_stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = trim(line);
        if (!line.empty()) lines.push_back(std::move(line));
    }
    if (lines.empty()) {
        error = "flat DSL tool call is empty";
        return false;
    }
    if (lines.size() == 1) return parse_compact(lines.front(), call, error);
    if (lines.front().rfind("open! ", 0) != 0) {
        error = "flat DSL must start with `open! TOOL_NAME`";
        return false;
    }
    const std::string tool_name = trim(lines.front().substr(6));
    if (tool_name.empty() || tool_name.find_first_of(" \t") != std::string::npos) {
        error = "flat DSL tool header must contain one exact tool name";
        return false;
    }
    const auto selected = std::find_if(tools.begin(), tools.end(), [&](const auto & tool) {
        return tool.name == tool_name;
    });
    if (selected == tools.end()) {
        error = "flat DSL selected a tool outside the available exact tool catalog";
        return false;
    }
    const auto schema = json::parse(selected->parameters, nullptr, false);
    if (!schema.is_object() || schema.value("type", std::string{}) != "object") {
        error = "flat DSL selected tool has no object input schema";
        return false;
    }

    flat_parse_state state;
    for (size_t index = 1; index < lines.size(); ++index) {
        // A continuation starts a new conjunct, rather than changing the
        // precedence of the expression on the preceding directive line.
        if (lines[index].front() == '&') {
            if (state.previous_condition_directive.empty()) {
                error = "flat DSL & continuation requires a preceding condition directive";
                return false;
            }
            lines[index] = state.previous_condition_directive + ": " + trim(lines[index].substr(1));
        }
        const size_t separator = lines[index].find(':');
        if (separator == std::string::npos) {
            error = "flat DSL argument line must use `field: value`";
            return false;
        }
        const std::string field = trim(lines[index].substr(0, separator));
        const std::string source = trim(lines[index].substr(separator + 1));
        if (field.empty()) {
            error = "flat DSL argument field name is empty";
            return false;
        }
        if (const auto * directive = find_flat_directive(schema, field)) {
            if (!append_directive(source, *directive, schema, field, state, error)) return false;
            continue;
        }
        state.previous_condition_directive.clear();

        const auto properties = schema.value("properties", json::object());
        const bool scalar_array_field = properties.is_object() && properties.contains(field) &&
            properties[field].is_object() && properties[field].value("type", std::string{}) == "array" &&
            properties[field].value("items", json::object()).is_object() &&
            properties[field]["items"].value("type", std::string{}) != "object" &&
            properties[field]["items"].value("type", std::string{}) != "array";
        if (scalar_array_field && source != "null" && (source.empty() || source.front() != '[')) {
            if (state.bracketed_array_fields.count(field)) {
                error = "flat DSL cannot mix a bracketed list with repeated lines for field: " + field;
                return false;
            }
            json values;
            if (!parse_flat_scalar_array(source, values, error)) return false;
            if (!state.arguments.contains(field)) state.arguments[field] = json::array();
            if (!state.arguments[field].is_array()) {
                error = "flat DSL repeated field conflicts with a non-array value: " + field;
                return false;
            }
            for (auto & item : values) state.arguments[field].push_back(std::move(item));
            continue;
        }

        json value;
        std::vector<std::variant<std::string, size_t>> value_path;
        const auto * declared_value = split_flat_path(field, value_path)
            ? flat_path_schema(schema, value_path) : nullptr;
        const bool declared_string_enum = declared_value && declared_value->is_object() &&
            declared_value->contains("enum") && (*declared_value)["enum"].is_array() &&
            std::any_of((*declared_value)["enum"].begin(), (*declared_value)["enum"].end(),
                [&](const json & item) { return item.is_string() && item.get<std::string>() == source; });
        if (declared_string_enum) {
            // Exact host-declared enum values such as >= need no quoting.
            // Other unquoted punctuation still follows the strict codec.
            value = source;
        } else if (!parse_flat_value(source, value, error)) {
            // A flat field owns the rest of its line. For an explicitly
            // string-typed field, bare text is unambiguous. Preserve strict
            // syntax for quoted values, structures and deferred references.
            const bool declared_string = declared_value && declared_value->is_object() &&
                declared_value->value("type",json()) == "string";
            if (!declared_string || source.empty() || source.find_first_of("\"[{$") == 0) return false;
            value=source;
            error.clear();
        }
        if (declared_value && declared_value->is_object() && declared_value->contains("enum") &&
                (*declared_value)["enum"].is_array() && !value.is_object() && !value.is_null() &&
                std::find((*declared_value)["enum"].begin(), (*declared_value)["enum"].end(), value) == (*declared_value)["enum"].end()) {
            error = "flat DSL value is outside the declared tool schema enum: " + field;
            return false;
        }
        if (value.is_array()) {
            std::vector<std::variant<std::string, size_t>> array_path;
            const auto * field_schema = split_flat_path(field, array_path)
                ? flat_path_schema(schema, array_path) : nullptr;
            if (field_schema == nullptr || !field_schema->is_object() ||
                    (!field_schema->value("type", std::string{}).empty() &&
                     field_schema->value("type", std::string{}) != "array")) {
                error = "flat DSL bracketed lists are valid only for array fields";
                return false;
            }
            for (const auto & item : value) {
                if (item.is_array() || item.is_object()) {
                    error = "flat DSL bracketed lists accept scalar values; use field paths or declared directives for nested items";
                    return false;
                }
            }
            if (state.arguments.contains(field) || state.bracketed_array_fields.count(field)) {
                error = "flat DSL cannot mix a bracketed list with repeated lines for field: " + field;
                return false;
            }
            state.bracketed_array_fields.insert(field);
            if (!assign_flat_path(state.arguments, array_path, 0, value, error)) return false;
            continue;
        }
        std::vector<std::variant<std::string, size_t>> path;
        if (!split_flat_path(field, path)) {
            error = "flat DSL field path is invalid: " + field;
            return false;
        }
        const auto root = path.empty() ? nullptr : std::get_if<std::string>(&path.front());
        const auto declared_properties = schema.value("properties", json::object());
        if (root == nullptr || !declared_properties.is_object() ||
                !declared_properties.contains(*root)) {
            error = "flat DSL field is not declared by the selected tool schema: " + field;
            return false;
        }
        if (value.is_null() && path.size() == 1 && std::holds_alternative<std::string>(path.front())) {
            const auto key = std::get<std::string>(path.front());
            const auto required = schema.value("required", json::array());
            if (std::find(required.begin(), required.end(), json(key)) == required.end()) {
                // A null on an optional flat field is the model's explicit
                // "unset" value; normalize it to omission, never an empty value.
                continue;
            }
        }
        if (path.size() == 1 && std::holds_alternative<std::string>(path.front()) &&
                schema["properties"].contains(field) &&
                schema["properties"][field].value("type", std::string{}) == "array" &&
                !find_flat_directive(schema, field)) {
            if (state.bracketed_array_fields.count(field)) {
                error = "flat DSL cannot mix a bracketed list with repeated lines for field: " + field;
                return false;
            }
            if (!state.arguments.contains(field)) state.arguments[field] = json::array();
            if (!state.arguments[field].is_array()) {
                error = "flat DSL repeated field conflicts with a non-array value: " + field;
                return false;
            }
            state.arguments[field].push_back(std::move(value));
        } else if (!assign_flat_path(state.arguments, path, 0, value, error)) {
            return false;
        }
    }
    call.name = tool_name;
    call.arguments_json = state.arguments.dump();
    error.clear();
    return true;
}

}
