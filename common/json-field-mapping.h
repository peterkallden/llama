#pragma once

#include <nlohmann/json.hpp>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// Typed mechanics only. Domain modules own field lists and projections.
namespace common_json_fields {
using json = nlohmann::ordered_json;
template <typename T> struct enum_contract;

template <typename T> struct field_codec {
    static json encode(const T & value) {
        if constexpr (std::is_enum_v<T>) return enum_contract<T>::name(value);
        else return value;
    }
    static void decode(const json & value, T & result) {
        if constexpr (std::is_enum_v<T>) {
            const auto text = value.get<std::string>();
            for (int index = 0; index <= enum_contract<T>::last; ++index) {
                const auto candidate = static_cast<T>(index);
                if (text == enum_contract<T>::name(candidate)) { result = candidate; return; }
            }
            if (!enum_contract<T>::unknown(result)) throw std::runtime_error("unsupported enum value: " + text);
        } else {
            if constexpr (std::is_same_v<T, std::string>) {
                if (!value.is_string()) throw std::runtime_error("expected a string");
            } else if constexpr (std::is_same_v<T, bool>) {
                if (!value.is_boolean()) throw std::runtime_error("expected a boolean");
            } else if constexpr (std::is_integral_v<T>) {
                if (!value.is_number_integer()) throw std::runtime_error("expected an integer");
                if constexpr (std::is_unsigned_v<T>) {
                    if (value.is_number_integer() && !value.is_number_unsigned() && value.get<int64_t>() < 0)
                        throw std::runtime_error("expected a nonnegative integer");
                }
            } else if (!value.is_number()) throw std::runtime_error("expected a number");
            value.get_to(result);
        }
    }
    static json schema() {
        if constexpr (std::is_enum_v<T>) {
            auto values = json::array();
            for (int index = 0; index <= enum_contract<T>::last; ++index)
                values.push_back(enum_contract<T>::name(static_cast<T>(index)));
            return {{"type", "string"}, {"enum", values}};
        } else if constexpr (std::is_same_v<T, std::string>) return {{"type", "string"}};
        else if constexpr (std::is_same_v<T, bool>) return {{"type", "boolean"}};
        else if constexpr (std::is_integral_v<T>) {
            json result = {{"type", "integer"}};
            if constexpr (std::is_unsigned_v<T>) result["minimum"] = 0;
            return result;
        } else {
            static_assert(std::is_floating_point_v<T>, "unsupported dataset field type");
            return {{"type", "number"}};
        }
    }
};

template <typename T> struct field_codec<std::optional<T>> {
    static json encode(const std::optional<T> & value) { return value ? field_codec<T>::encode(*value) : json(); }
    static void decode(const json & value, std::optional<T> & result) {
        if (value.is_null()) result.reset();
        else { T item{}; field_codec<T>::decode(value, item); result = std::move(item); }
    }
    static json schema() { return {{"anyOf", json::array({field_codec<T>::schema(), {{"type", "null"}}})}}; }
};

template <typename T> struct field_codec<std::vector<T>> {
    static json encode(const std::vector<T> & value) {
        auto result = json::array();
        for (const auto & item : value) result.push_back(field_codec<T>::encode(item));
        return result;
    }
    static void decode(const json & value, std::vector<T> & result) {
        if (!value.is_array()) throw std::runtime_error("expected an array");
        result.clear();
        for (const auto & item : value) { T decoded{}; field_codec<T>::decode(item, decoded); result.push_back(std::move(decoded)); }
    }
    static json schema() { return {{"type", "array"}, {"items", field_codec<T>::schema()}}; }
};

struct json_writer {
    json value = json::object();
    template <typename T> void operator()(const char * name, const T & field, const json & = json::object()) { value[name] = field_codec<T>::encode(field); }
    template <typename T, typename Fields> void object(const char * name, const T & field, Fields && fields) {
        json_writer nested;
        fields(field, nested);
        value[name] = std::move(nested.value);
    }
};
struct json_reader {
    const json & value;
    template <typename T> void operator()(const char * name, T & field) const {
        const auto item = value.find(name);
        if (item == value.end()) return; // Old stored records retain typed defaults.
        try { field_codec<T>::decode(*item, field); }
        catch (const std::exception & exception) { throw std::runtime_error(std::string(name) + ": " + exception.what()); }
    }
};
struct schema_writer {
    json value = {{"type", "object"}, {"properties", json::object()}};
    template <typename T> void operator()(const char * name, const T &, const json & attributes = json::object()) {
        auto schema = field_codec<T>::schema();
        for (const auto & attribute : attributes.items()) schema[attribute.key()] = attribute.value();
        value["properties"][name] = std::move(schema);
    }
    template <typename T, typename Fields> void object(const char * name, const T & field, Fields && fields) {
        schema_writer nested;
        fields(field, nested);
        value["properties"][name] = std::move(nested.value);
    }
};

} // namespace common_json_fields
