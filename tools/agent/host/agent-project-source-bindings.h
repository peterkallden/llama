#pragma once
// Host assembly for source-scoped adapters. Provider instances are isolated by
// namespace, project, source and analysis configuration. No model input becomes
// a root or an executable; source IDs resolve through approved host records.
#include "agent/tooling/adapters/adapter-bindings.h"
#include "agent-diagnostics-config.h"
#include "agent/sandbox/sandbox-host-config.h"

void agent_bind_project_sources(common_native_tool_bindings & bindings,
    agent_resource_store & store, const agent_host_diagnostics_config & diagnostics,
    const common_agent_sandbox_host_config & sandbox,
    const std::string & legacy_namespace, const std::string & legacy_project);
void agent_start_project_source_index(const common_agent_scope & scope,
    const nlohmann::ordered_json & source, const agent_host_diagnostics_config & diagnostics);

void agent_stop_project_source_index(const common_agent_scope & scope, const std::string & source_id);

void agent_validate_project_source_profiles(const nlohmann::ordered_json & source,
    const common_agent_sandbox_host_config & sandbox);

nlohmann::ordered_json agent_project_source_index_status(const common_agent_scope & scope,
    const nlohmann::ordered_json & source, const agent_host_diagnostics_config & diagnostics);

// Declare before host services in main. Join index workers and release providers
// before process-wide watcher and parser dependencies enter static destruction.
struct agent_project_source_index_lifetime {
    ~agent_project_source_index_lifetime();
};

// Host-only cache preparation for an already authorized source/profile. The
// deterministic private path enables restart reuse; it grants no source access.
std::string agent_project_source_index_database(const common_agent_scope & scope,
    const nlohmann::ordered_json & source, const nlohmann::ordered_json & profile,
    const agent_host_diagnostics_config & diagnostics);
