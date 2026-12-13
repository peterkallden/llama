#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

#include <nlohmann/json.hpp>
#include "utf8-bounds.h"

using common_agent_projection_json = nlohmann::ordered_json;

inline common_agent_projection_json common_agent_project_observation_json(
        const common_agent_projection_json & value, size_t depth, size_t max_depth,
        size_t max_object_fields, size_t max_array_items, size_t max_string_chars) {
    if (value.is_string()) {
        auto text = value.get<std::string>();
        if (text.size() > max_string_chars) text.resize(common_utf8_prefix_bytes(text, max_string_chars));
        return text;
    }
    if (value.is_primitive() || value.is_null()) return value;
    const bool leaf_only = depth >= max_depth;
    if (value.is_array()) {
        common_agent_projection_json out = common_agent_projection_json::array();
        for (size_t i = 0; i < std::min(value.size(), max_array_items); ++i) {
            // Keep a scalar prefix without expanding containers or shifting indexes.
            if (leaf_only && !value[i].is_primitive()) break;
            out.push_back(common_agent_project_observation_json(value[i], depth + 1, max_depth, max_object_fields, max_array_items, max_string_chars));
        }
        return out;
    }
    common_agent_projection_json out = common_agent_projection_json::object();
    // Result status, references, and bounded summaries are more useful for
    // continuation than arbitrary early fields in a large provider payload.
    static const std::array<const char *, 29> priority = {"status", "error", "failure_code", "retryable",
        "full_result_ref", "full_result_bytes", "full_result_retention", "project_source", "session_id", "state", "stop_generation", "receipt_uri", "receipt_ref", "debug_replay", "reproduction", "source_snapshot", "unit", "output_resources", "resources", "resource_ref", "resource_refs", "resource_uri", "dataset_ref", "dataset_refs", "dataset_uri",
        "summary", "result_summary", "content_summary", "result_truncated"};
    for (const auto * key : priority) if (value.contains(key) && out.size() < max_object_fields &&
            (!leaf_only || value.at(key).is_primitive()))
        out[key] = common_agent_project_observation_json(value.at(key), depth + 1, max_depth, max_object_fields, max_array_items, max_string_chars);
    for (const auto & item : value.items()) {
        if (out.size() >= max_object_fields) break;
        if (out.contains(item.key())) continue;
        if (leaf_only && !item.value().is_primitive()) continue;
        out[item.key()] = common_agent_project_observation_json(item.value(), depth + 1, max_depth, max_object_fields, max_array_items, max_string_chars);
    }
    // Empty projected arrays must not imply that the source contained no items.
    common_agent_projection_json omitted_items = common_agent_projection_json::object();
    for (const auto & item : value.items()) {
        if (item.value().is_array() && out.contains(item.key()) && out[item.key()].is_array() &&
                out[item.key()].size() < item.value().size())
            omitted_items[item.key()] = item.value().size() - out[item.key()].size();
    }
    if (!omitted_items.empty()) out["projection_omitted_items"] = std::move(omitted_items);
    const size_t omitted = value.size() > out.size() ? value.size() - out.size() : 0;
    if (omitted > 0 && out.size() < max_object_fields) out["omitted_field_count"] = omitted;
    return out;
}
