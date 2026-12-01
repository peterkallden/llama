#include "agent-mcp-library-skills.h"
#include "../daemon/agent-template-library.h"
#include <cstdio>

bool agent_mcp_load_library_skills(
        const std::vector<common_agent_template_library_config> & libraries,
        common_memory_store & memories, common_plan_store & plans, agent_resource_store & resources,
        const agent_mcp_caller_policy & policy, const common_agent_template_library_snapshot * verified,
        agent_mcp_skill_catalog & catalog, std::string & error) {
    common_agent_template_library_snapshot snapshot;
    std::map<std::string, common_agent_bootstrap_package> packages;
    std::vector<std::string> diagnostics;
    if (!read_agent_template_libraries(libraries, memories, plans, resources, snapshot, packages, diagnostics, verified)) {
        error = "Skills library verification is unavailable";
        return false;
    }
    agent_mcp_project_skills(snapshot, packages, policy, catalog, diagnostics);
    for (const auto & diagnostic : diagnostics) std::fprintf(stderr, "MCP Skills unavailable: %s\n", diagnostic.c_str());
    error.clear();
    return true;
}

bool agent_mcp_read_skill_method(const agent_mcp_skill_catalog & catalog,
        const std::string & method, const agent_mcp_json & params, agent_mcp_json & result, std::string & error) {
    if (method == "skills/list") return catalog.list(params, result, error);
    if (method == "resources/list") { result = {{"resources", agent_mcp_json::array()}}; catalog.append_resources(result); return true; }
    if (!params.contains("uri") || !params["uri"].is_string()) { error = "uri must be a string"; return false; }
    const auto uri = params["uri"].get<std::string>();
    if (method == "skills/get") return catalog.get(uri, result, error);
    if (method == "resources/read") return catalog.read(uri, result, error);
    error = "unknown skill read operation"; return false;
}
