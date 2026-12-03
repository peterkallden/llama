#pragma once
// Transport-neutral authenticated caller ceiling. Client/model input cannot widen it.
#include <string>
#include <vector>

struct agent_caller_policy {
    std::string caller_id;
    std::string audience;
    std::string namespace_id;
    std::string project_id;
    std::string tool_profile;
    std::vector<std::string> allowed_tools;
    bool allow_writes = false;
    bool allow_admin = false;
    bool allow_project_selection = false;
};
