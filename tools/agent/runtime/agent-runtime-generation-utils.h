#pragma once

#include "agent-runtime-assembly.h"

#include <string>
#include <vector>

std::string make_agent_runtime_generation_trace_id(
    const common_agent_request & request,
    common_agent_generation_purpose purpose);

std::string describe_agent_runtime_generation_failure(
    const char * label,
    const common_agent_generation_result & result);

common_agent_generation_options make_agent_runtime_generation_options(
    const common_agent_generation_config & generation_config,
    int n_predict);

common_agent_generation_request make_agent_runtime_generation_request(
    const common_agent_request & request,
    common_agent_generation_purpose purpose,
    std::vector<common_chat_msg> messages,
    common_agent_generation_options options,
    std::string json_schema = {},
    std::vector<common_chat_tool> tools = {},
    common_chat_tool_choice tool_choice = COMMON_CHAT_TOOL_CHOICE_NONE);

// Project accepted native input into model context without exposing external form data or granting authority.
void append_agent_native_input_context(const common_agent_request &, std::vector<common_chat_msg> &);
