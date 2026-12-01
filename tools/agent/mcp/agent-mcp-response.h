#pragma once

#include <nlohmann/json.hpp>
#include <string>

// Transport-neutral classification before a method-specific result is decoded.
// A task handle or input request is never a successful terminal tool result.
enum class agent_mcp_response_kind { complete, input_required, task };
struct agent_mcp_response {
    agent_mcp_response_kind kind = agent_mcp_response_kind::complete;
    nlohmann::ordered_json value;
};
bool agent_mcp_parse_response(const nlohmann::ordered_json & value,
    agent_mcp_response & response, std::string & error);
