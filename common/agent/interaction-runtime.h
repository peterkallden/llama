#pragma once

// Resident, host-owned continuation values for a suspended runtime slice.
// This is neither wire input nor a restart checkpoint. It contains no callbacks,
// execution handles or interaction owner, avoiding ownership cycles. The saved
// plan and current caller policy still authorize every resumed operation.
#include "contracts/agent-request.h"
#include <set>

struct common_agent_interaction_runtime_checkpoint {
    std::string namespace_id, project_id, session_id;
    common_agent_deliberation_policy policy;
    common_agent_cognitive_state cognitive_state;
    size_t max_reflection_rounds = 0;
    bool late_escalation_used = false;
    bool research_reopened = false;
    bool research_completed = false;
    std::string prompt;
    std::string reflection_followup_context;
    std::string research_synthesis_context;
    std::optional<common_agent_synthesis_state> synthesis_state;
    std::optional<common_agent_research_result> research_result;
    std::vector<std::string> guidance;
    std::set<std::string> executed_step_ids;
    std::string last_complete_draft;
    std::string last_complete_draft_evidence;
    common_agent_review_checklist checklist;
};

struct common_agent_result;
class common_agent_tool_runtime;
// Restore only host-captured values and intersect remaining budgets. This does
// not restore write/tool authority or bypass current execution-envelope checks.
bool common_agent_restore_input_runtime(common_agent_request &, common_agent_result &,
    const common_agent_tool_runtime *,
    const std::shared_ptr<const common_agent_interaction_runtime_checkpoint> &);

struct common_agent_runtime_turn_context;
// Refresh values common to an acquisition pause and a saved-plan pause. The
// caller retains its frame-local draft, review checklist and consumed counters.
void common_agent_capture_input_values(common_agent_interaction_runtime_checkpoint &,
    const common_agent_runtime_turn_context &);
