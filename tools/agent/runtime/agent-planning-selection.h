#pragma once

#include "agent/agent-inference.h"
#include "agent/learning/blueprint-selector.h"
#include "tools/agent/runtime/agent-runtime-package-io.h"
#include "tools/agent/runtime/agent-route-compiler.h"

#include <memory>
#include <map>
#include <optional>
#include <string>
#include <vector>

struct common_agent_generation_config;
class agent_tool_view;

struct common_agent_workflow_selection_result {
    std::optional<common_plan_workflow_binding> binding;
    std::string reason;
    std::optional<common_agent_generated_text_result> generation;
};

struct common_agent_workflow_action_selection_result {
    std::optional<common_agent_tool_argument_binding> action;
    std::string reason;
    std::optional<common_agent_generated_text_result> generation;
    bool missing_grounded_identifier = false;
};

// Interpret an explicit source preference independently from tool arguments.
// An empty result means that the user did not name a specific source.
bool select_agent_research_source(common_agent_inference &, const common_agent_generation_config &,
    const common_agent_request &, const std::string & task,
    const std::vector<std::string> & available_sources, std::vector<std::string> & sources, std::string & error,
    const std::map<std::string, std::string> & source_descriptions = {});

bool select_agent_research_assessment(common_agent_inference &, const common_agent_generation_config &,
    const common_agent_request &, const common_agent_research_gap &, const common_agent_research_evidence &,
    common_agent_research_assessment &, int & decoded_tokens, std::string & error);

bool select_agent_research_comparison(common_agent_inference &, const common_agent_generation_config &,
    const common_agent_request &, const common_agent_research_gap &,
    const std::vector<common_agent_research_evidence> &, common_agent_research_source_comparison &,
    int & decoded_tokens, std::string & error);

bool select_agent_research_no_action(common_agent_inference &, const common_agent_generation_config &,
    const common_agent_request &, std::string & message, std::string & error, std::string * clarification = nullptr);

// Eligibility derives only from declared tool prerequisites and host context.
bool common_agent_workflow_tool_eligible(const common_agent_request &,
    const common_chat_tool &, std::string & error);

// Select one exact tool and schema-valid argument object inside a compiled
// workflow route. The host later owns plan IDs, dependencies and materializing
// any deterministic A* prefix.
// A projected model contract is validated separately from the canonical call;
// pass the authorized execution view when host and model schemas differ.
common_agent_workflow_action_selection_result select_agent_planning_workflow_action(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    const common_agent_request & request,
    const std::vector<common_chat_tool> & tools,
    const std::vector<common_agent_tool_argument_binding> & fixed_bindings,
    const std::vector<std::string> & host_resolved_dataset_tools,
    common_agent_tool_output_format output_format,
    std::string & error,
    bool research_context = false,
    const agent_tool_view * tool_view = nullptr);

// Interpret the result independently, through the existing DSL/JSON selection
// boundary. The runtime owns persistence and subsequent contract checks.
bool select_agent_planning_result_requirement(common_agent_inference &,
    const common_agent_generation_config &, const common_agent_request &,
    const common_plan_state &, const common_plan_step &,
    const std::vector<common_chat_tool> &, std::string &, std::string &,
    common_agent_generated_text_result * generation = nullptr);

// Materialize a later declared transition using the same DSL/native action
// generator, with case baselines drawn only from successful completed steps.
bool select_agent_planning_workflow_transition_arguments(
    common_agent_inference &, const common_agent_generation_config &,
    const common_agent_request &, const std::vector<common_chat_tool> &,
    const common_plan_state &, const common_plan_observation &,
    const common_plan_workflow_transition &, const std::string &,
    std::string &, std::string &, const agent_tool_view * tool_view = nullptr);

// Choose one exact entity id from a host-recorded observation.  The caller
// validates the result against the same observation before binding it.
// Resolve an optional declared entry choice before materializing its tool step.
bool select_agent_planning_workflow_entry(
    common_agent_inference & inference,
    const common_agent_generation_config & config,
    const common_agent_request & request,
    common_plan_workflow_definition & definition,
    std::string & choice,
    std::string & error);

bool select_agent_planning_workflow_candidate(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    const common_agent_request & request,
    const common_plan_observation & observation,
    const common_plan_workflow_transition & transition,
    std::string & candidate_id,
    std::string & error,
    bool explain_choice = false);

struct common_agent_route_selection_result {
    std::optional<std::string> clarification;
    std::optional<std::string> route_id;
    float confidence = 0.0f;
    std::string reason;
    std::optional<common_agent_generated_text_result> generation;
};

common_agent_route_selection_result select_agent_planning_route(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    const common_agent_request & request,
    const common_agent_route_catalog & catalog,
    std::string & error,
    bool continuation_choice = false);

common_agent_workflow_selection_result select_agent_planning_blueprint_workflow(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    const common_agent_request & request,
    const std::vector<common_plan_workflow_binding> & bindings,
    std::string & error);

std::unique_ptr<common_blueprint_selector> make_agent_planning_blueprint_selector(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config);

struct common_agent_plan_selection_result {
    std::optional<std::string> plan_id;
    float confidence = 0.0f;
    std::string reason;
    bool invalid_selection = false;
    std::optional<common_agent_generated_text_result> generation;
};

common_agent_plan_selection_result select_agent_planning_plan_result(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    const common_agent_request & request,
    const std::vector<common_plan_state> & candidates,
    std::string & error);

std::optional<std::string> select_agent_planning_plan(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    const common_agent_request & request,
    const std::vector<common_plan_state> & candidates,
    std::string & error);

struct common_agent_blueprint_binding_result {
    bool applied = false;
    size_t bound_steps = 0;
    std::string reason;
    std::optional<common_agent_generated_text_result> generation;
};

common_agent_blueprint_binding_result bind_agent_planning_blueprint_tools_result(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    agent_tool_view & tool_view,
    const common_agent_request & request,
    common_plan_store & store,
    const std::string & plan_id,
    std::string & error);

bool bind_agent_planning_blueprint_tools(
    common_agent_inference & inference,
    const common_agent_generation_config & generation_config,
    agent_tool_view & tool_view,
    const common_agent_request & request,
    common_plan_store & store,
    const std::string & plan_id,
    std::string & error);
