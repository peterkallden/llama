#pragma once
#include "resource/resource-contract.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

struct common_tool_resource_read_result {
    agent_resource_descriptor resource;
    std::string representation = "text";
    std::string content;
    std::string content_encoding;
};

struct common_tool_resource_inspect_result {
    agent_resource_descriptor resource;
    std::vector<std::string> available_representations = {"text"};
};

struct common_tool_resource_read_range {
    int64_t offset = 0;
    size_t bytes_read = 0;
    size_t requested_bytes = 0;
    size_t remaining_bytes = 0;
    bool has_more = false;
    bool resource_complete = false;
    bool resource_has_more = false;
    std::optional<size_t> next_offset;
};

nlohmann::ordered_json common_tool_resource_descriptor_to_json(
    const agent_resource_descriptor & descriptor);

nlohmann::ordered_json common_tool_resource_read_result_to_json(
        const common_tool_resource_read_result & result);

nlohmann::ordered_json common_tool_resource_inspect_result_to_json(
        const common_tool_resource_inspect_result & result);


nlohmann::ordered_json common_tool_resource_read_range_to_json(const common_tool_resource_read_range & range);
nlohmann::ordered_json common_tool_resource_read_result_json_schema();
nlohmann::ordered_json common_tool_resource_inspect_result_json_schema();
