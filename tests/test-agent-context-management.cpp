#ifdef NDEBUG
#undef NDEBUG
#endif

#include "agent/context/conversation-context.h"
#include "agent/context/observation-projection.h"
#include "tools/agent/host/agent-host-config.h"
#include "tools/agent/resource/agent-resource-processor-defaults.h"
#include "tools/agent/runtime/agent-session-context-store.h"

#include <cassert>
#include <memory>

int main() {
    using json = nlohmann::ordered_json;
    json debug_receipt = {{"schema", "development-execution-receipt.v1"},
        {"operation_id", "debug/start"}, {"workspace_id", "fixture"}, {"artifacts", json::array()},
        {"project_source", {{"source_id", "issued-source"}}}, {"session_id", "issued-session"}};
    const auto debug_projection = common_agent_project_observation_json(debug_receipt, 0, 4, 4, 2, 64);
    assert(debug_projection["project_source"]["source_id"] == "issued-source");
    assert(debug_projection["session_id"] == "issued-session");
    std::string error;
    auto blobs = std::make_shared<agent_in_memory_blob_store>();
    agent_catalogued_resource_store resources(blobs, std::make_unique<agent_in_memory_resource_catalog>());

    agent_session_context_store session(&resources, "ns-a", "session-a", true);
    common_agent_conversation_segment user;
    user.request_id = "request-1";
    user.turn_id = "turn-old";
    user.role = common_agent_conversation_role::user;
    user.content = "Always preserve this exact instruction.";
    assert(session.append(user, error));
    user.turn_id = "turn-retry";
    assert(session.append(user, error)); // request identity, not regenerated turn id, is idempotent

    common_agent_conversation_segment assistant;
    assistant.request_id = "request-1";
    assistant.turn_id = "turn-old";
    assistant.role = common_agent_conversation_role::assistant;
    assistant.content = "Recorded answer.";
    assistant.evidence_refs = {"resource://source/1", "observation:obs-1"};
    assert(session.append(assistant, error));

    auto conflict = user;
    conflict.content = "Conflicting retry.";
    assert(!session.append(conflict, error));
    assert(error.find("conflicting") != std::string::npos);

    std::vector<common_agent_conversation_segment> segments;
    std::optional<common_agent_context_checkpoint> checkpoint;
    uint64_t epoch = 0;
    assert(session.load(segments, checkpoint, epoch, error));
    assert(segments.size() == 2 && epoch == 1);

    common_agent_context_checkpoint saved;
    saved.summary = "The request has been answered.";
    saved.current_goal = "Continue the same task.";
    saved.decisions = {"Use the verified source."};
    saved.covered_turn_refs = {segments.front().resource_uri};
    saved.protected_instruction_refs = {segments.front().resource_uri};
    saved.plan_refs = {"plan:research-1"};
    saved.evidence_refs = {"observation:obs-1", "resource://source/1"};
    saved.memory_refs = {"memory:fact-1"};
    assert(session.save_checkpoint(saved, error));
    assert(saved.revision == 1 && saved.next_sequence == 3);

    common_agent_conversation_segment later_user;
    later_user.request_id = "request-2";
    later_user.turn_id = "turn-2";
    later_user.role = common_agent_conversation_role::user;
    later_user.content = "Continue with the source details.";
    assert(session.append(later_user, error));

    // Reconstruct the store facade over the same resource backend to model a
    // daemon/session-host restart while preserving immutable resources.
    agent_session_context_store restarted(&resources, "ns-a", "session-a", true);
    assert(restarted.load(segments, checkpoint, epoch, error));
    assert(segments.size() == 3 && checkpoint && checkpoint->revision == 1);
    const json unverified{{"text","UNVERIFIED REVIEW TEXT"},{"review_status","unverified"},
        {"stop_reason","review_budget_exhausted"},{"issues",json::array()}};
    assert(restarted.append_unverified_draft("request-2","turn-2",unverified,error));
    agent_session_context_store after_review_restart(&resources,"ns-a","session-a",true);
    assert(after_review_restart.load(segments,checkpoint,epoch,error));
    assert(segments.size()==3);
    for(const auto & segment:segments) assert(segment.content.find("UNVERIFIED REVIEW TEXT")==std::string::npos);
    assert(!after_review_restart.append_unverified_draft("missing-request","turn-2",unverified,error));
    const nlohmann::ordered_json progress{{"schema","review-progress.v1"},{"plan_id","saved-plan"},
        {"paused",true},{"accepted",false},{"parts",nlohmann::ordered_json::array()},
        {"remaining",nlohmann::ordered_json::array({{{"description","Review remaining evidence"}}})}};
    assert(after_review_restart.append_review_progress("request-2","turn-2",progress,error));
    assert(!after_review_restart.append_review_progress("missing-request","turn-2",progress,error));
    agent_session_context_store after_progress_restart(&resources,"ns-a","session-a",true);
    assert(after_progress_restart.load(segments,checkpoint,epoch,error));
    assert(segments.size()==3); // Display progress never enters model history as an accepted assistant answer.

    auto composition = compose_common_agent_conversation_context(segments, &*checkpoint, 1, 4096);
    assert(composition.used_checkpoint);
    assert(composition.rendered_history.find("UNVERIFIED REVIEW TEXT")==std::string::npos);
    assert(composition.missing_protected_refs.empty());
    assert(common_agent_projected_conversation_context_chars(composition, 40) > composition.rendered_history.size() + 40);
    assert(composition.rendered_history.find("Always preserve this exact instruction.") != std::string::npos);
    assert(composition.rendered_history.find("resource://source/1") != std::string::npos);
    assert(composition.rendered_history.find("Use the verified source.") != std::string::npos);
    assert(composition.rendered_history.find("Plan ref: plan:research-1") != std::string::npos);
    assert(composition.rendered_history.find("Evidence ref: resource://source/1") != std::string::npos);
    assert(composition.rendered_history.find("Memory ref: memory:fact-1") != std::string::npos);
    assert(std::find(composition.included_sections.begin(), composition.included_sections.end(), "checkpoint") != composition.included_sections.end());
    assert(std::find(composition.included_sections.begin(), composition.included_sections.end(), "evidence_references") != composition.included_sections.end());

    // A failed review must remain visible on the next turn and after restart,
    // while a retry with the same request can still save an accepted answer.
    agent_session_context_store blocked_session(&resources, "ns-a", "blocked-session", true);
    user.request_id = "blocked-request"; user.turn_id = "blocked-turn";
    assert(blocked_session.append(user, error));
    common_agent_review_progress blocked;
    blocked.blocked_reason = "Case creation failed; no case was created.";
    assert(blocked_session.append_blocked_outcome("blocked-request", "blocked-turn", blocked, "plan-1", error));
    assert(blocked_session.append_blocked_outcome("blocked-request", "blocked-turn", blocked, "plan-1", error));
    agent_session_context_store blocked_restart(&resources, "ns-a", "blocked-session", true);
    std::vector<common_agent_conversation_segment> blocked_segments;
    std::optional<common_agent_context_checkpoint> blocked_checkpoint;
    uint64_t blocked_epoch = 0;
    assert(blocked_restart.load(blocked_segments, blocked_checkpoint, blocked_epoch, error));
    assert(blocked_segments.size() == 2);
    assert(common_agent_conversation_same_request(blocked_segments.back(), "blocked-request"));
    const auto blocked_context = compose_common_agent_conversation_context(blocked_segments, nullptr, 2, 8192);
    assert(blocked_context.rendered_history.find("Case creation failed; no case was created.") != std::string::npos);
    assert(blocked_context.rendered_history.find("work blocked and unfinished") != std::string::npos);
    auto accepted = assistant;
    accepted.request_id = "blocked-request"; accepted.turn_id = "retry-turn";
    assert(blocked_restart.append(accepted, error));
    blocked.accepted = true;
    assert(!blocked_restart.append_blocked_outcome("blocked-request", "retry-turn", blocked, "plan-1", error));

    auto too_small = compose_common_agent_conversation_context(segments, &*checkpoint, 1, 8);
    assert(!too_small.missing_protected_refs.empty());
    assert(!common_agent_conversation_token_pressure(0, 10000, 10000));
    assert(!common_agent_conversation_token_pressure(4096, 2000, 768));
    assert(common_agent_conversation_token_pressure(4096, 3000, 768));
    assert(common_agent_conversation_token_pressure(512, 0, 768));
    const auto graph_query = common_agent_conversation_graph_query(
        "Find the current component", std::string(700, 'h'), false);
    assert(graph_query.find("Find the current component") == 0);
    assert(graph_query.size() > 512 && graph_query.find(std::string(20, 'h')) < 512);
    assert(common_agent_conversation_graph_query(
        "Find the current component", "old history", true) == "Find the current component");
    assert(common_agent_conversation_graph_query("", "old history", true).empty());

    agent_session_context_store other_scope(&resources, "ns-b", "session-a", true);
    assert(other_scope.load(segments, checkpoint, epoch, error));
    assert(segments.empty() && !checkpoint);

    assert(restarted.begin_new_epoch(error));
    assert(restarted.load(segments, checkpoint, epoch, error));
    assert(epoch == 2 && segments.empty() && !checkpoint);

    agent_session_context_store transient(nullptr, "ns", "transient-session", false);
    common_agent_conversation_segment transient_user;
    transient_user.request_id = "t1";
    transient_user.turn_id = "t1";
    transient_user.role = common_agent_conversation_role::user;
    transient_user.content = "transient";
    assert(transient.append(transient_user, error));
    assert(transient.load(segments, checkpoint, epoch, error) && segments.size() == 1);
    assert(transient.begin_new_epoch(error));
    assert(transient.load(segments, checkpoint, epoch, error) && segments.empty() && epoch == 2);

    const json observation = {{"payload", "large"}, {"status", "ok"},
        {"resource_ref", "resource://important"}, {"details", json::array({1, 2, 3})}};
    const auto projected = common_agent_project_observation_json(observation, 0, 4, 4, 2, 64);
    assert(projected.is_object() && projected.at("status") == "ok");
    assert(projected.at("resource_ref") == "resource://important");
    assert(projected.at("details").is_array());

    agent_host_config config;
    assert(parse_agent_host_config_json(json::object(), config, error));
    assert(config.sandbox.defaults.limits.max_output_bytes == 65536);
    assert(agent_resource_processor_default_sandbox_output_bytes(
        "resource.processor.pdf.page_image") == 4 * 1024 * 1024);
    assert(agent_resource_processor_default_sandbox_output_bytes(
        "resource.processor.ocr.tesseract") == 4 * 1024 * 1024);
    assert(agent_resource_processor_default_sandbox_output_bytes("developer-build") == 0);
    assert(agent_resource_processor_default_sandbox_timeout_ms(
        "resource.processor.pdf.page_image") == 180000);
    assert(agent_resource_processor_default_sandbox_timeout_ms(
        "resource.processor.ocr.tesseract") == 180000);
    assert(agent_resource_processor_default_sandbox_timeout_ms("developer-build") == 0);

    agent_host_config processor_config;
    const json processor_limits = {
        {"sandbox", {
            {"workspace", {{"root", "workspaces"}}},
            {"classes", {
                {"resource.processor.pdf.page_image", {{"filesystem", "artifact_write"}}},
                {"resource.processor.ocr.tesseract", {{"max_output_bytes", 2097152}, {"timeout_ms", 120000}}},
            }},
        }},
    };
    assert(parse_agent_host_config_json(processor_limits, processor_config, error));
    assert(processor_config.sandbox.classes.at("resource.processor.pdf.page_image")
        .limits.max_output_bytes == 4 * 1024 * 1024);
    assert(processor_config.sandbox.classes.at("resource.processor.pdf.page_image")
        .limits.timeout_ms == 180000);
    assert(processor_config.sandbox.classes.at("resource.processor.ocr.tesseract")
        .limits.max_output_bytes == 2097152);
    assert(processor_config.sandbox.classes.at("resource.processor.ocr.tesseract")
        .limits.timeout_ms == 120000);
    const auto serialized = agent_host_config_to_json(config);
    const auto & management = serialized.at("runtime").at("context_management");
    assert(management.at("enabled") == true);
    assert(management.at("persist_session") == true);
    assert(management.at("semantic_compaction") == true);
    assert(management.at("recent_turns") == 2);
    assert(management.at("summary_max_tokens") == 512);
    assert(management.at("max_summary_calls_per_turn") == 1);

    agent_host_config disabled_config;
    assert(parse_agent_host_config_json(json{{"runtime", {{"context_management", {
        {"enabled", false}, {"persist_session", false}, {"semantic_compaction", false},
        {"recent_turns", 4}, {"summary_max_tokens", 256},
        {"max_summary_calls_per_turn", 0}, {"max_history_chars", 4096}}}}}},
        disabled_config, error));
    const auto disabled_json = agent_host_config_to_json(disabled_config);
    const auto & disabled = disabled_json.at("runtime").at("context_management");
    assert(disabled.at("enabled") == false);
    assert(disabled.at("persist_session") == false);
    assert(disabled.at("semantic_compaction") == false);
    assert(disabled.at("recent_turns") == 4);
    assert(disabled.at("summary_max_tokens") == 256);
    assert(disabled.at("max_summary_calls_per_turn") == 0);
    assert(disabled.at("max_history_chars") == 4096);
}
