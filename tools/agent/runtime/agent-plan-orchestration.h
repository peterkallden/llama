#pragma once

#include "../runtime/agent-runtime-tooling.h"

#include "agent/agent-scope.h"
#include "agent/contracts/agent-events.h"
#include "agent/agent-inference.h"
#include "agent/learning/blueprint-selector.h"
#include "agent-route-compiler.h"
#include "memory/memory-store.h"
#include "plan/plan-store.h"
#include "runtime/runtime-trace.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

struct common_agent_generation_config;
class common_agent_interaction_state;

struct common_agent_orchestration_config {
    std::string prompt;
    std::string agent_plan = "auto";
    std::string agent_blueprint = "auto";
    std::string agent_bootstrap = "none";
    std::string agent_import;
    std::string agent_export;
    common_blueprint_instance_materializer blueprint_instance_materializer;
    // Host-supplied graph retrieval query, independent of the composed prompt.
    std::optional<std::string> graph_query;
    // Selected by the ordinary model plan selector, built only from scoped
    // host records. A successor gets new budgets and no inherited authority.
    std::optional<common_plan_observation> prior_work_checkpoint;
    bool explicit_blueprint_turn = false;
};

struct common_agent_orchestration_build_config {
    std::string prompt;
    std::string agent_plan = "auto";
    std::string agent_blueprint = "auto";
    std::string agent_bootstrap = "none";
    std::string agent_import;
    std::string agent_export;
    common_blueprint_instance_materializer blueprint_instance_materializer;
};

common_agent_orchestration_config make_agent_orchestration_config(
    common_agent_orchestration_build_config config);

struct common_agent_bootstrap_runtime_config {
    std::function<bool(const std::string & text, std::vector<float> & embedding, std::string & error)> embed_procedure;
};

bool maybe_install_agent_bootstrap(
    common_memory_store & memory_store,
    common_plan_store & plan_store,
    const common_agent_orchestration_config & config,
    const common_agent_bootstrap_runtime_config & runtime_config,
    const common_agent_scope & scope,
    std::string & current_plan_id,
    std::vector<common_blueprint_candidate> & installed_blueprint_candidates,
    std::string & error);

bool maybe_export_agent_package(
    common_memory_store & memory_store,
    common_plan_store & plan_store,
    const common_agent_orchestration_config & config,
    const common_agent_scope & scope,
    bool & exported,
    std::string & error);

struct common_agent_orchestration_runtime_context {
    common_agent_inference & inference;
    const common_agent_generation_config & generation_config;
    const common_agent_orchestration_config & config;
    common_memory_store & memory_store;
    std::string & current_plan_id;
    const common_agent_scope & scope;
    common_plan_store & plan_store;
    const std::vector<common_blueprint_candidate> & installed_blueprint_candidates;
    const std::optional<common_memory_policy_pack> * policy_pack = nullptr;
    const common_agent_runtime_tooling * tooling = nullptr;
    common_agent_route_candidate & selected_route;
    bool & route_selected;
    std::vector<common_memory_hit> & route_procedure_memories;
    std::vector<common_agent_event> & pre_turn_events;
    std::vector<common_runtime_trace_entry> & pre_turn_trace;
    common_agent_tool_output_format tool_output_format = common_agent_tool_output_format::compact_dsl;
    const std::vector<common_agent_tool_argument_binding> * tool_argument_bindings = nullptr;
    // Initial attachment orientation is a host-owned route, not a model route
    // classification or model-selected tool action.
    bool attachment_orientation = false;
    std::optional<common_plan_observation> * prior_work_checkpoint = nullptr;
    std::shared_ptr<common_agent_interaction_state> interaction;
};

bool maybe_auto_select_plan(
    const common_agent_orchestration_runtime_context & context,
    std::string & error);

bool maybe_auto_select_blueprint(
    const common_agent_orchestration_runtime_context & context,
    std::string & error);

bool maybe_select_agent_route(
    const common_agent_orchestration_runtime_context & context,
    common_agent_route_candidate & selected_route,
    bool & route_selected,
    std::string & error,
    const std::vector<std::string> & excluded_routes = {});

std::vector<common_chat_tool> common_agent_workflow_action_candidates(
    const std::vector<common_chat_tool> & route_tools,
    const common_agent_route_candidate & route);

// New automatic tasks have a stable identity bound to the complete caller scope.
std::string make_agent_automatic_blueprint_plan_id(const common_agent_scope & scope);
