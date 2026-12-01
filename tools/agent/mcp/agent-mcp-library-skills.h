#pragma once
#include "agent-mcp-skills.h"
#include "resource/resource-contract.h"

// Host adapter: refresh scope and verified receipts for every read. A daemon can
// additionally pin exports to its already verified startup snapshot.
bool agent_mcp_load_library_skills(
    const std::vector<common_agent_template_library_config> & libraries,
    common_memory_store & memories, common_plan_store & plans, agent_resource_store & resources,
    const agent_mcp_caller_policy & policy, const common_agent_template_library_snapshot * verified,
    agent_mcp_skill_catalog & catalog, std::string & error);
bool agent_mcp_read_skill_method(const agent_mcp_skill_catalog & catalog,
    const std::string & method, const agent_mcp_json & params, agent_mcp_json & result, std::string & error);
