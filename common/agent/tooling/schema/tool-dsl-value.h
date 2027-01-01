#pragma once
#include <nlohmann/json.hpp>
#include "tool-output-codec.h"
#include <string>
#include <variant>
#include <vector>
namespace agent_tool_dsl_detail {
using json = nlohmann::ordered_json;
std::string trim(const std::string & value);
bool identifier_char(char value);
bool parse_identifier(const std::string & text, size_t & position, std::string & value);
bool parse_value(const std::string & text, size_t & position, json & value, std::string & error, size_t depth = 0);
bool split_flat_path(const std::string & path, std::vector<std::variant<std::string, size_t>> & parts);
bool assign_flat_path(json & target, const std::vector<std::variant<std::string, size_t>> & parts, size_t depth, const json & value, std::string & error);
const json * flat_path_schema(const json & schema, const std::vector<std::variant<std::string, size_t>> & parts);
bool parse_arguments(const std::string & text, size_t & position, bool call_style, json & arguments, std::string & error);
bool parse_compact(const std::string & input, common_agent_tool_call & call, std::string & error);
}
