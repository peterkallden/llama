#pragma once
#include "skill-bundle.h"

// Validate immutable file content at the package boundary; identity is owned by the package.
bool common_agent_validate_skill_files(const common_agent_skill_bundle & bundle, std::string & error);
