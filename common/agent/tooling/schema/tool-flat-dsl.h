#pragma once
#include "tool-output-codec.h"
namespace agent_tool_dsl_detail {
bool parse_flat_compact(const std::string & input, const std::vector<common_chat_tool> & tools, common_agent_tool_call & call, std::string & error);
}
