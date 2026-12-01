#pragma once

#include "agent-mcp-server-protocol.h"
#include "agent-mcp-auth.h"
#include "agent/template-library.h"
#include "agent/agent-bootstrap.h"
#include <map>

// Read-only rendering of verified methodology. No inference, execution, or storage writes.
// Revision-bound URIs are derived after rendering; only exact manifest files can be read.
struct agent_mcp_skill_export {
    agent_mcp_json manifest;
    std::map<std::string, std::string> files;
};
struct agent_mcp_skill_catalog {
    std::vector<agent_mcp_skill_export> skills;
    std::string revision;
    bool list(const agent_mcp_json & params, agent_mcp_json & result, std::string & error) const;
    bool get(const std::string & uri, agent_mcp_json & result, std::string & error) const;
    bool read(const std::string & uri, agent_mcp_json & result, std::string & error) const;
    void append_resources(agent_mcp_json & result) const;
};

void agent_mcp_project_skills(const common_agent_template_library_snapshot & snapshot,
    const std::map<std::string, common_agent_bootstrap_package> & packages,
    const agent_mcp_caller_policy & policy, agent_mcp_skill_catalog & catalog,
    std::vector<std::string> & diagnostics);
