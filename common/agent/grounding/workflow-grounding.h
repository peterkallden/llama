#pragma once
#include "agent/contracts/agent-request.h"
#include "agent/thinking/research/research-verifier.h"

struct common_agent_grounding_result {
    bool passed = true;
    std::string summary;
    std::string clarification_question;
    nlohmann::ordered_json records = nlohmann::ordered_json::array();
};
bool common_agent_workflow_requires_claims(const common_plan_state &);
std::string common_agent_grounded_draft_schema();
std::string common_agent_grounded_draft_grammar(const nlohmann::ordered_json & handles);
common_agent_grounding_result common_agent_verify_workflow(
    const common_agent_request &, const common_plan_state &, common_plan_verification_phase,
    const std::string & step_id, const std::string & arguments, const std::string & result,
    const std::string & canonical_tool_name = {});

// Host-built bounded handles are the only model-selectable claim sources.
nlohmann::ordered_json common_agent_workflow_claim_handles(
    const common_agent_request &, const common_plan_state &, std::string * diagnostic = nullptr);
bool common_agent_parse_grounded_draft(const std::string &, bool json_format,
    std::string & answer, nlohmann::ordered_json & claims, std::string & error);
common_agent_grounding_result common_agent_verify_declared_claims(
    const nlohmann::ordered_json & claims, const nlohmann::ordered_json & handles,
    std::vector<common_agent_research_verification_claim> & verified_claims);

// Shared typed result profiles for selection, validation and persisted steps.
bool common_agent_result_contract_available(const std::string & operation, const std::string & profile);
std::string common_agent_result_requirement_schema(const std::string & profile);
bool common_agent_validate_result_requirement(const std::string & profile,
    const std::string &, std::string & normalized, std::string & error);

std::string common_agent_render_result_requirements(const common_plan_state &);

// Opt-in bounded snapshots for learning replay; ordinary verification records
// and disabled inference are unchanged. Fixed dependencies are host-resolved.
common_agent_grounding_result common_agent_collect_workflow_learning_checks(
    const common_agent_request &, const common_plan_state &, common_plan_verification_phase,
    const std::string &, const std::string &, const std::string &,
    nlohmann::ordered_json &, const std::string & canonical_tool_name = {});
std::string common_agent_replay_workflow_learning_check(
    const nlohmann::ordered_json &, const nlohmann::ordered_json & arguments,
    const nlohmann::ordered_json & result);

// Wrap prose as data and attach host evidence without attributing it to the model.
std::string common_agent_attach_grounded_evidence(const std::string & answer,
    const nlohmann::ordered_json & handles);

// Carry a single materialized source identity into dataset tool arguments.
// Explicit bindings remain authoritative.
bool common_agent_bind_materialized_dataset(
    const common_plan_observation & source,
    const std::vector<common_chat_tool> & tools,
    std::vector<common_agent_tool_argument_binding> & bindings,
    std::string & error);

// Bounded observed dimension candidates for a declared membership check.
// This is discovery context, never a substitute for membership verification.
std::string common_agent_render_workflow_dimension_candidates(
    const common_agent_request &, const common_plan_observation &, size_t char_budget = 4096);
