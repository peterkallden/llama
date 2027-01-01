#include "tool-dsl-value.h"

#include <cctype>
#include <utility>

namespace agent_tool_dsl_detail {
std::string trim(const std::string & value) {
    size_t first = 0;
    while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
    size_t last = value.size();
    while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1]))) --last;
    return value.substr(first, last - first);
}

bool identifier_char(char value) {
    return std::isalnum(static_cast<unsigned char>(value)) ||
        value == '_' || value == '.' || value == '-';
}

bool parse_identifier(const std::string & text, size_t & position, std::string & value) {
    const size_t start = position;
    while (position < text.size() && identifier_char(text[position])) ++position;
    if (position == start) return false;
    value = text.substr(start, position - start);
    return true;
}

static bool parse_quoted(const std::string & text, size_t & position, json & value, std::string & error) {
    if (position >= text.size() || text[position] != '"') {
        error = "compact DSL string must start with a double quote";
        return false;
    }
    const size_t start = position++;
    bool escaped = false;
    while (position < text.size()) {
        const char character = text[position++];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (character == '\\') {
            escaped = true;
        } else if (character == '"') {
            const auto parsed = json::parse(text.substr(start, position - start), nullptr, false);
            if (parsed.is_discarded() || !parsed.is_string()) {
                error = "compact DSL string is not valid JSON string syntax";
                return false;
            }
            value = parsed;
            return true;
        }
    }
    error = "compact DSL string is unterminated";
    return false;
}

bool parse_value(const std::string & text, size_t & position, json & value, std::string & error, size_t depth);

static bool parse_value_object(const std::string & text, size_t & position, json & value, std::string & error, size_t depth) {
    if (depth >= 12) {
        error = "compact DSL value nesting exceeds the supported depth";
        return false;
    }
    ++position; // {
    value = json::object();
    while (position < text.size()) {
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (position < text.size() && text[position] == '}') {
            ++position;
            return true;
        }
        std::string key;
        if (!parse_identifier(text, position, key)) {
            error = "compact DSL object key is invalid";
            return false;
        }
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (position >= text.size() || text[position] != '=') {
            error = "compact DSL object field must be key=value";
            return false;
        }
        ++position;
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        json field;
        if (!parse_value(text, position, field, error, depth + 1)) return false;
        if (value.contains(key)) {
            error = "compact DSL object repeats field: " + key;
            return false;
        }
        value[key] = std::move(field);
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (position < text.size() && text[position] == ';') {
            ++position;
            continue;
        }
        if (position < text.size() && text[position] == '}') {
            ++position;
            return true;
        }
        error = "compact DSL object fields must be separated by semicolons";
        return false;
    }
    error = "compact DSL object is unterminated";
    return false;
}

static bool parse_value_array(const std::string & text, size_t & position, json & value, std::string & error, size_t depth) {
    if (depth >= 12) {
        error = "compact DSL value nesting exceeds the supported depth";
        return false;
    }
    ++position; // [
    value = json::array();
    while (position < text.size()) {
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (position < text.size() && text[position] == ']') {
            ++position;
            return true;
        }
        json item;
        if (!parse_value(text, position, item, error, depth + 1)) return false;
        value.push_back(std::move(item));
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (position < text.size() && text[position] == ',') {
            ++position;
            continue;
        }
        if (position < text.size() && text[position] == ']') {
            ++position;
            return true;
        }
        error = "compact DSL array values must be comma-separated";
        return false;
    }
    error = "compact DSL array is unterminated";
    return false;
}

bool parse_value(const std::string & text, size_t & position, json & value, std::string & error, size_t depth) {
    if (position < text.size() && text[position] == '"') {
        return parse_quoted(text, position, value, error);
    }
    if (position < text.size() && text[position] == '{') {
        return parse_value_object(text, position, value, error, depth);
    }
    if (position < text.size() && text[position] == '[') {
        return parse_value_array(text, position, value, error, depth);
    }
    const size_t start = position;
    while (position < text.size() && !std::isspace(static_cast<unsigned char>(text[position])) &&
            text[position] != ',' && text[position] != ')' && text[position] != ']' &&
            text[position] != '}' && text[position] != ';') {
        // An indexed result reference is one scalar, including its closing
        // bracket. Leave enclosing array delimiters to parse_value_array.
        if (text[start] == '$' && text[position] == '[') {
            ++position;
            const size_t index_start = position;
            while (position < text.size() && text[position] >= '0' && text[position] <= '9') ++position;
            if (position == index_start || position >= text.size() || text[position] != ']') {
                error = "compact DSL result reference requires a nonnegative integer index in brackets";
                return false;
            }
            ++position;
            continue;
        }
        ++position;
    }
    if (position == start) {
        error = "compact DSL argument value is missing";
        return false;
    }
    const std::string token = text.substr(start, position - start);
    if (token == "true" || token == "false") {
        value = token == "true";
        return true;
    }
    if (token == "null") {
        value = nullptr;
        return true;
    }
    const auto number = json::parse(token, nullptr, false);
    if (!number.is_discarded() && number.is_number()) {
        value = number;
        return true;
    }
    if (token.find_first_not_of(text[start] == '$'
            ? "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./:-$[]"
            : "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./:-$") != std::string::npos) {
        error = "compact DSL value must be quoted, boolean, number or identifier";
        return false;
    }
    value = token;
    return true;
}

bool split_flat_path(const std::string & path, std::vector<std::variant<std::string, size_t>> & parts) {
    parts.clear();
    size_t position = 0;
    while (position < path.size()) {
        const size_t key_start = position;
        while (position < path.size() &&
                (std::isalnum(static_cast<unsigned char>(path[position])) ||
                 path[position] == '_' || path[position] == '-')) ++position;
        if (position == key_start) return false;
        std::string key = path.substr(key_start, position - key_start);
        parts.emplace_back(std::move(key));
        while (position < path.size() && path[position] == '[') {
            ++position;
            const size_t start = position;
            while (position < path.size() && std::isdigit(static_cast<unsigned char>(path[position]))) ++position;
            if (start == position || position >= path.size() || path[position++] != ']') return false;
            size_t index = 0;
            try {
                index = static_cast<size_t>(std::stoull(path.substr(start, position - start - 1)));
            } catch (...) {
                return false;
            }
            parts.emplace_back(index);
        }
        if (position == path.size()) break;
        if (path[position++] != '.' || position == path.size()) return false;
    }
    return !parts.empty();
}

const json * flat_path_schema(
        const json & schema, const std::vector<std::variant<std::string, size_t>> & parts) {
    const json * current = &schema;
    for (const auto & part : parts) {
        if (!current->is_object()) return nullptr;
        if (const auto * key = std::get_if<std::string>(&part)) {
            if (!current->contains("properties") || !(*current)["properties"].is_object() ||
                    !(*current)["properties"].contains(*key)) return nullptr;
            current = &(*current)["properties"][*key];
        } else {
            if (current->value("type", std::string{}) != "array" || !current->contains("items")) return nullptr;
            current = &(*current)["items"];
        }
    }
    return current;
}

bool assign_flat_path(
        json & target,
        const std::vector<std::variant<std::string, size_t>> & parts,
        size_t depth,
        const json & value,
        std::string & error) {
    if (depth >= parts.size()) {
        error = "flat DSL path has no destination";
        return false;
    }
    if (const auto * key = std::get_if<std::string>(&parts[depth])) {
        if (!target.is_object()) {
            error = "flat DSL path expected an object before field " + *key;
            return false;
        }
        if (depth + 1 == parts.size()) {
            if (target.contains(*key)) {
                error = "flat DSL repeats field path: " + *key;
                return false;
            }
            target[*key] = value;
            return true;
        }
        const bool next_is_index = std::holds_alternative<size_t>(parts[depth + 1]);
        if (!target.contains(*key)) target[*key] = next_is_index ? json::array() : json::object();
        return assign_flat_path(target[*key], parts, depth + 1, value, error);
    }
    const size_t index = std::get<size_t>(parts[depth]);
    if (!target.is_array() || index > target.size()) {
        error = "flat DSL array indexes must be contiguous and match an array field";
        return false;
    }
    if (index == target.size()) {
        const bool next_is_index = depth + 1 < parts.size() &&
            std::holds_alternative<size_t>(parts[depth + 1]);
        target.push_back(depth + 1 == parts.size()
            ? value
            : (next_is_index ? json::array() : json::object()));
        if (depth + 1 == parts.size()) return true;
    }
    return assign_flat_path(target[index], parts, depth + 1, value, error);
}

bool parse_arguments(
        const std::string & text,
        size_t & position,
        bool call_style,
        json & arguments,
        std::string & error) {
    arguments = json::object();
    while (position < text.size()) {
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (call_style && position < text.size() && text[position] == ',') {
            ++position;
            while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        }
        if (position >= text.size() || (call_style && text[position] == ')')) break;
        std::string key;
        if (!parse_identifier(text, position, key)) {
            error = "compact DSL argument name is invalid";
            return false;
        }
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (position >= text.size() || text[position] != '=') {
            error = "compact DSL argument must be key=value";
            return false;
        }
        ++position;
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        json value;
        if (!parse_value(text, position, value, error)) return false;
        if (arguments.contains(key)) {
            error = "compact DSL repeats argument: " + key;
            return false;
        }
        arguments[key] = std::move(value);
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
        if (!call_style) continue;
        if (position < text.size() && text[position] != ',' && text[position] != ')') {
            error = "compact DSL call arguments must be comma-separated";
            return false;
        }
    }
    return true;
}

bool parse_compact(const std::string & input, common_agent_tool_call & call, std::string & error) {
    const std::string text = trim(input);
    if (text.empty() || text.find('\n') != std::string::npos || text.find('\r') != std::string::npos) {
        error = "compact DSL must be exactly one non-empty line";
        return false;
    }

    size_t position = 0;
    bool call_style = false;
    if (text.rfind("open!", 0) == 0) {
        position = 5;
        while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
    } else {
        call_style = true;
    }
    if (!parse_identifier(text, position, call.name)) {
        error = "compact DSL has no valid tool name";
        return false;
    }
    while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
    if (call_style) {
        if (position >= text.size() || text[position] != '(') {
            error = "compact DSL call syntax requires parentheses";
            return false;
        }
        ++position;
    }
    json arguments;
    if (!parse_arguments(text, position, call_style, arguments, error)) return false;
    if (call_style) {
        if (position >= text.size() || text[position] != ')') {
            error = "compact DSL call syntax is missing closing parenthesis";
            return false;
        }
        ++position;
    }
    while (position < text.size() && std::isspace(static_cast<unsigned char>(text[position]))) ++position;
    if (position != text.size()) {
        error = "compact DSL has trailing content after the tool call";
        return false;
    }
    call.arguments_json = arguments.dump();
    return true;
}

}
