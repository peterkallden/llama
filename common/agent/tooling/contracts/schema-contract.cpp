#include "agent/tooling/contracts/schema-contract.h"
#include "utf8-bounds.h"

#include <nlohmann/json.hpp>
#include <regex>

using json = nlohmann::ordered_json;

namespace {

bool validate_value(
        const json & value,
        const json & schema,
        const std::string & field,
        std::string & error,
        size_t depth = 0) {
    if (!schema.is_object() || depth > 32) {
        error = "contract schema is invalid or exceeds the nesting limit";
        return false;
    }
    const auto validate_alternatives = [&](const char * key, bool exactly_one) {
        if (!schema.contains(key)) return true;
        if (!schema.at(key).is_array() || schema.at(key).empty()) {
            error = std::string("contract schema has an invalid ") + key;
            return false;
        }
        size_t matches = 0;
        std::string alternative_errors;
        size_t index=0;
        for (const auto & alternative : schema.at(key)) {
            std::string candidate_error;
            if (validate_value(value, alternative, field, candidate_error, depth + 1)) {
                ++matches;
            } else if (index<4) {
                if (!alternative_errors.empty()) alternative_errors += "; ";
                alternative_errors += "alternative "+std::to_string(index+1)+": "+candidate_error.substr(0,256);
            }
            ++index;
        }
        const bool valid = exactly_one ? matches == 1 : matches > 0;
        if (!valid) {
            error = std::string("contract field '") + field + "' does not match " + key;
            if (exactly_one && matches > 1) {
                error += ": expected exactly one matching alternative, got " + std::to_string(matches);
            } else if (!alternative_errors.empty()) {
                error += ": " + alternative_errors;
            }
        }
        return valid;
    };
    if (schema.contains("allOf")) {
        if (!schema.at("allOf").is_array()) {
            error = "contract schema has an invalid allOf";
            return false;
        }
        for (const auto & component : schema.at("allOf")) {
            if (!validate_value(value, component, field, error, depth + 1)) return false;
        }
    }
    if (!validate_alternatives("anyOf", false) || !validate_alternatives("oneOf", true)) return false;
    const auto matches_type = [&value](const std::string & type) {
        return (type == "string" && value.is_string()) ||
            (type == "integer" && value.is_number_integer()) ||
            (type == "number" && value.is_number()) ||
            (type == "boolean" && value.is_boolean()) ||
            (type == "array" && value.is_array()) ||
            (type == "object" && value.is_object()) ||
            (type == "null" && value.is_null());
    };
    if (schema.contains("type")) {
        const auto & declared = schema.at("type");
        bool type_ok = false;
        if (declared.is_string()) {
            type_ok = matches_type(declared.get_ref<const std::string &>());
        } else if (declared.is_array() && !declared.empty()) {
            for (const auto & alternative : declared) {
                if (!alternative.is_string()) {
                    error = "contract schema has an invalid type alternative";
                    return false;
                }
                type_ok = matches_type(alternative.get_ref<const std::string &>()) || type_ok;
            }
        } else {
            error = "contract schema has an invalid type declaration";
            return false;
        }
        if (!type_ok) { error = "contract field '" + field + "' has invalid type; expected " + declared.dump() + ", received " + value.type_name(); return false; }
    }
    if (schema.contains("enum")) {
        bool found = false;
        for (const auto & allowed : schema["enum"]) if (allowed == value) { found = true; break; }
        if (!found) {
            error = "contract field '" + field + "' is not an allowed value; expected one of " + schema["enum"].dump().substr(0, 512);
            return false;
        }
    }
    if (schema.contains("const") && schema.at("const") != value) {
        error = "contract field '" + field + "' is not the required constant";
        return false;
    }
    if (value.is_string()) {
        if(schema.contains("pattern")) {
            try {
                if(!schema["pattern"].is_string() || !std::regex_search(value.get_ref<const std::string &>(),std::regex(schema["pattern"].get<std::string>()))) {
                    error="contract field '"+field+"' does not match its required pattern";return false;
                }
            } catch(const std::regex_error &) {error="contract field '"+field+"' has an invalid schema pattern";return false;}
        }
        const auto size = common_utf8_codepoint_count(value.get_ref<const std::string &>());
        if (schema.contains("minLength") && size < schema["minLength"].get<size_t>()) {
            error = "contract field '" + field + "' is too short (" + std::to_string(size) +
                " characters; minimum " + std::to_string(schema["minLength"].get<size_t>()) + ")";
            return false;
        }
        if (schema.contains("maxLength") && size > schema["maxLength"].get<size_t>()) {
            error = "contract field '" + field + "' is too long (" + std::to_string(size) +
                " characters; maximum " + std::to_string(schema["maxLength"].get<size_t>()) + ")";
            return false;
        }
    }
    if (value.is_number()) {
        const auto number = value.get<double>();
        if (schema.contains("minimum") && number < schema["minimum"].get<double>()) { error = "contract field '" + field + "' is below its minimum (minimum " + schema["minimum"].dump() + ")"; return false; }
        if (schema.contains("maximum") && number > schema["maximum"].get<double>()) { error = "contract field '" + field + "' exceeds its maximum (maximum " + schema["maximum"].dump() + ")"; return false; }
    }
    if (value.is_array()) {
        if (schema.contains("minItems") && value.size() < schema["minItems"].get<size_t>()) { error = "contract field '" + field + "' has too few items (minimum " + schema["minItems"].dump() + ")"; return false; }
        if (schema.contains("maxItems") && value.size() > schema["maxItems"].get<size_t>()) { error = "contract field '" + field + "' has too many items (maximum " + schema["maxItems"].dump() + ")"; return false; }
        if (schema.contains("items")) for (size_t i = 0; i < value.size(); ++i) if (!validate_value(value[i], schema["items"], field + "[" + std::to_string(i) + "]", error, depth + 1)) return false;
    }
    if (value.is_object()) {
        const auto required = schema.value("required", json::array());
        for (const auto & key : required) {
            if (!key.is_string() || !value.contains(key.get<std::string>())) {
                const std::string missing = key.is_string() ? key.get<std::string>() : "<invalid-schema-key>";
                error = "required contract field is missing: " +
                    (field.empty() ? missing : field + "." + missing);
                return false;
            }
        }
        const auto properties = schema.value("properties", json::object());
        const auto additional = schema.value("additionalProperties", json(true));
        for (const auto & item : value.items()) {
            if (properties.is_object() && properties.contains(item.key())) {
                if (!validate_value(item.value(), properties.at(item.key()),
                        field.empty() ? item.key() : field + "." + item.key(), error, depth + 1)) return false;
            } else if (additional.is_boolean() && !additional.get<bool>()) {
                error = "unexpected contract field: " + (field.empty() ? item.key() : field + "." + item.key());
                return false;
            } else if (additional.is_object() && !validate_value(item.value(), additional,
                    field.empty() ? item.key() : field + "." + item.key(), error, depth + 1)) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

bool common_json_contract_parse_object(const std::string & input_json, common_json_contract_value & object, std::string & error) {
    object = json::parse(input_json, nullptr, false);
    if (!object.is_object()) { error = "contract input must be a JSON object"; return false; }
    error.clear();
    return true;
}

bool common_json_contract_required_string(const common_json_contract_value & object, const char * key, size_t max_length,
        std::string & value, std::string & error) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) { error = std::string("contract field '") + key + "' must be a string"; return false; }
    value = it->get<std::string>();
    if (value.empty() || value.size() > max_length) { error = std::string("contract field '") + key + "' is out of bounds"; return false; }
    return true;
}

bool common_json_contract_optional_string_array(const common_json_contract_value & object, const char * key,
        size_t max_items, size_t per_item_max_length, std::vector<std::string> & values, std::string & error) {
    values.clear();
    const auto it = object.find(key);
    if (it == object.end()) return true;
    if (!it->is_array() || it->size() > max_items) { error = std::string("contract field '") + key + "' must be a bounded string array"; return false; }
    for (const auto & item : *it) {
        if (!item.is_string() || item.get_ref<const std::string &>().size() > per_item_max_length) { error = std::string("contract field '") + key + "' contains an invalid string"; return false; }
        values.push_back(item.get<std::string>());
    }
    return true;
}

bool common_json_contract_optional_unit_number(const common_json_contract_value & object, const char * key,
        float default_value, float & value, std::string & error) {
    value = default_value;
    const auto it = object.find(key);
    if (it == object.end()) return true;
    if (!it->is_number()) { error = std::string("contract field '") + key + "' must be a number"; return false; }
    value = it->get<float>();
    if (value < 0.0f || value > 1.0f) { error = std::string("contract field '") + key + "' must be between zero and one"; return false; }
    return true;
}

bool common_schema_normalize_and_validate_object(const std::string & input_json, const std::string & schema_json,
        std::string & normalized_json, std::string & error) {
    try {
        // Native invokers may normalize in place, so parse both arguments before
        // clearing an output string that can alias either input.
        const auto input = json::parse(input_json, nullptr, false);
        const auto schema = json::parse(schema_json, nullptr, false);
        normalized_json.clear();
        if (!input.is_object()) { error = "contract input must be a JSON object"; return false; }
        if (!schema.is_object() || !schema.contains("type") || !schema["type"].is_string() ||
                schema["type"] != "object") {
            error = "contract schema must describe an object";
            return false;
        }
        if (!validate_value(input, schema, "", error)) return false;
        normalized_json = input.dump();
        error.clear();
        return true;
    } catch (const json::exception &) {
        normalized_json.clear();
        error = "contract schema contains an invalid JSON type or bound";
        return false;
    }
}
