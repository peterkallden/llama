#pragma once
#include <nlohmann/json.hpp>
#include <cstddef>
#include <optional>
#include <string>

inline constexpr size_t common_tool_web_preview_max_bytes = 1024;

struct common_tool_web_search_result {
    nlohmann::ordered_json results;
    std::string provider;
    std::optional<bool> truncated;
    std::optional<size_t> total_results;
};

struct common_tool_web_fetch_result {
    std::string url;
    std::string final_url;
    int status = 0;
    std::string content_type;
    std::string title;
    std::string text;
    bool truncated = false;
};

struct common_tool_web_fetch_inline_result {
    std::string url;
    std::string final_url;
    int status = 0;
    std::string content_type;
    std::string title;
    std::string text_excerpt;
    size_t text_length = 0;
    bool truncated = false;
    std::string resource_ref;
    bool preview_truncated = false;
};

nlohmann::ordered_json common_tool_web_search_result_to_json(
    const common_tool_web_search_result & result);

nlohmann::ordered_json common_tool_web_fetch_result_to_json(
    const common_tool_web_fetch_result & result);

nlohmann::ordered_json common_tool_web_fetch_inline_result_to_json(
    const common_tool_web_fetch_inline_result & result);

common_tool_web_fetch_inline_result common_tool_web_fetch_make_inline_result(
    const common_tool_web_fetch_result & result,
    std::string resource_ref = {},
    size_t max_preview_bytes = common_tool_web_preview_max_bytes);

nlohmann::ordered_json common_tool_web_fetch_inline_result_json_schema();
