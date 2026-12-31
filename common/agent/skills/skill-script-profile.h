#pragma once
#include <string>
#include <vector>

// Host-owned interpreter selection; skill metadata never grants these profiles.
struct common_agent_skill_script_profile {
    std::string program;
    std::vector<std::string> arguments;
    std::string execution_class = "skill-script";
};
