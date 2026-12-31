#pragma once

#include "agent/data-store.h"
#include "agent/operation-review.h"
#include "agent/sandbox/sandbox-contract.h"
#include "agent/tooling/contracts/tool-runtime-contract.h"
#include "memory/memory-store.h"
#include "plan/plan-store.h"
#include "resource/resource-contract.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

class agent_resource_processing_provider;
struct common_agent_template_library_snapshot;
struct common_agent_sandbox_host_config;

// Runtime-owned bindings shared by adapter families. This is deliberately
// separate from the registration entry point so a family header does not
// pull in the complete adapter router.
struct common_native_tool_bindings {
    common_agent_scope tool_scope;
    std::shared_ptr<const common_agent_template_library_snapshot> template_libraries;
    std::shared_ptr<const common_agent_sandbox_host_config> skill_sandbox;
    std::map<std::string, std::string> operation_reviews;
    std::string operation_review_policy_id;
    std::shared_ptr<common_agent_interaction_state> operation_review_state;
    std::function<bool()> operation_dispatch_allowed;
    // Populated only in the host's isolated first-party user-review executor.
    // Ordinary model and native tool bindings leave this empty.
    std::string investigation_reviewer_id;
    bool allow_network = false;
    common_memory_store * memory_store = nullptr;
    common_plan_store * plan_store = nullptr;
    common_memory_query memory_query;
    const std::string * plan_id = nullptr;
    std::string repository_root;
    nlohmann::ordered_json project_source = nullptr;
    bool project_source_pinned = false;
    std::function<nlohmann::ordered_json(const common_source_reference &)> check_project_source;
    std::function<bool(const std::string &, const std::string &, common_native_tool_bindings &, std::string &)> resolve_project_source;
    std::function<common_tool_execution_result(const std::string &, const std::string &)> project_sources;

    nlohmann::ordered_json development_test_metadata = nlohmann::ordered_json::array();
    // Read-only projection of the final caller tool view, not an execution grant.
    std::function<bool(const std::string &)> tool_available;
    std::optional<bool> sandbox_backend_available;
    std::function<common_tool_execution_result(const std::string &)> web_search;
    std::function<common_tool_execution_result(const std::string &)> web_fetch;
    std::function<common_tool_execution_result(const std::string &)> openapi_connect;
    // Host-owned stateful semi-oracle tool facade. The host binds session,
    // ruleset provenance, state, level and budget; model input is only DSL.
    std::function<common_tool_execution_result(const std::string &, const std::string &)> semi_oracle;
    // Read-only, host-resolved prediction over verified FlyDelta lifecycle
    // observations. The callback accepts opaque observation references only.
    std::function<common_tool_execution_result(const std::string &)> prediction_predict;
    agent_resource_runtime resource_runtime;
    agent_resource_processing_provider * resource_processing_service = nullptr;
    agent_resource_processing_provider_factory resource_processing_provider_factory;
    common_agent_data_store * data_store = nullptr;
    std::function<common_tool_execution_result(const std::string &)> document_tables;
    std::function<common_tool_execution_result(const std::string &)> document_table;
    std::function<common_tool_execution_result(const std::string &, const std::string &)> dataset_from_resource;
    // Canonical source-code analysis bindings. The diagnostics callbacks below
    // remain available to explicitly configured legacy tool definitions.
    std::function<common_tool_execution_result(const std::string &)> code_symbols;
    std::function<common_tool_execution_result(const std::string &)> code_references;
    std::function<common_tool_execution_result(const std::string &)> code_calls;
    std::function<common_tool_execution_result(const std::string &)> code_syntax;
    std::string code_compile_commands;
    std::function<common_tool_execution_result()> code_status;
    std::function<common_tool_execution_result()> code_refresh;
    std::function<common_tool_execution_result(const std::string &)> diagnostics_symbol;
    std::function<common_tool_execution_result(const std::string &)> diagnostics_references;
    std::function<common_tool_execution_result(const std::string &)> diagnostics_call_hierarchy;
    std::function<common_tool_execution_result(const std::string &)> diagnostics_native_crash;
    std::function<bool(const std::string &, std::vector<float> &, std::string &)> embed_memory_query;
    std::function<common_tool_execution_result(const std::string &)> memory_remember_proposal;
    std::function<common_tool_execution_result(common_agent_sandbox_request)> sandbox_execute;
    std::function<common_tool_execution_result(const std::string &, const std::string &)> debug_command;
};
