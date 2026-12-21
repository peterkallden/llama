#pragma once

#include "agent-daemon-flydelta.h"
#include "flydelta/state.h"

#include "agent-daemon-adapter.h"
#include "../adaptation/flydelta-teaching-material-store.h"
#include "../adaptation/agent-learning-lifecycle-store.h"

#include "../cli/agent-cli-host-adapter.h"
#include "../runtime/agent-planning-selection.h"
#include "../runtime/agent-inference-capacity-gate.h"
#include "../runtime/agent-model-loaders.h"
#include "../runtime/agent-server-context-host.h"
#include "agent/adaptation/flydelta/flydelta-activation.h"
#include "agent/adaptation/flydelta/flydelta-bootstrap-zoom-state-store.h"
#include "agent/adaptation/flydelta/flydelta-alpha-response-search.h"
#include "agent/adaptation/flydelta/flydelta-evaluator.h"
#include "agent/adaptation/flydelta/flydelta-coefficient-search.h"
#include "agent/adaptation/flydelta/flydelta-concept.h"
#include "agent/adaptation/flydelta/flydelta-collection.h"
#include "agent/adaptation/flydelta/flydelta-concept-capture.h"
#include "agent/adaptation/flydelta/flydelta-deep-search.h"
#include "agent/adaptation/flydelta/flydelta-model-adapter.h"
#include "agent/adaptation/flydelta/flydelta-representation-augmentation-state-store.h"
#include "agent/adaptation/flydelta/flydelta-representation-diagnostics.h"
#include "agent/adaptation/flydelta/flydelta-search-pipeline.h"
#include "agent/adaptation/flydelta/flydelta-semantic-decision.h"
#include "agent/adaptation/flydelta/oracles/suite.h"
#include "agent/adaptation/flydelta/oracles/dataset-operation.h"
#include "agent/adaptation/flydelta/flydelta-sideband-review-store.h"
#include "hash/hash.h"
#include "tools/server/server-context.h"
#include "llama.h"
#include "agent/agent-scope.h"
#include "tools/agent/cli/agent-cli-memory-tools.h"
#include "memory/memory-in-memory.h"
#include "plan/plan-in-memory.h"
#include "../data/agent-data-store-factory.h"
#ifdef LLAMA_MEMORY_USE_COZO
#include "memory/cozo/memory-cozo.h"
#endif
#ifdef LLAMA_PLAN_USE_COZO
#include "plan/cozo/plan-cozo.h"
#endif
#ifdef LLAMA_MEMORY_USE_SQLITE
#include "memory/sqlite/memory-sqlite.h"
#endif
#ifdef LLAMA_PLAN_USE_SQLITE
#include "plan/sqlite/plan-sqlite.h"
#endif

#include <cstdio>
#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <functional>
#include <nlohmann/json.hpp>
#include <mutex>
#include <set>
#include <unordered_map>
#include <utility>


namespace agent_daemon_flydelta_internal {

using json = nlohmann::ordered_json;

struct daemon_flydelta_factorized_direction {
    std::shared_ptr<const common_flydelta_low_rank_basis> basis;
    std::shared_ptr<const std::vector<float>> flattened_basis;
    std::vector<float> normalized_coefficients;
    std::string source_ref;
    std::string basis_fingerprint;
    std::string batch_id;
    std::string wave_id;
    std::string phase;
    std::string strategy;
    bool batch_eligible = false;
    std::string batch_ineligible_reason;
};

struct daemon_flydelta_resource_provider {
    std::shared_ptr<common_agent_server_context_host> host;
    agent_resource_store * resources = nullptr;
    agent_resource_read_authority authority;
    std::string model_profile_fingerprint;
    std::string capture_layout_revision;
    // Set only on a host-admitted concept worker; never widens ordinary resource.read.
    std::string learning_material_group_ref;
    std::shared_ptr<common_flydelta_teaching_material_runtime> teaching_material_runtime;
    int n_predict = 0;
    int n_threads = 0;
    size_t model_n_embd = 0;
    size_t model_n_layers = 0;
    std::string dose_mode = "direction_dose";
    std::string dose_calibration_ref;
    size_t search_model_call_budget = 256;
    common_flydelta_outcome_guidance_config outcome_guidance_config;
    std::shared_ptr<common_flydelta_outcome_guidance_projection_cache> outcome_projection_cache =
        std::make_shared<common_flydelta_outcome_guidance_projection_cache>();
    // Host-owned semantic dispatch for the existing verification seam. It is
    // built from the same configured provider contracts as runtime tools; it
    // is not a second evaluator store or an execution path.
    common_flydelta_oracle_registry oracle_registry;
    // The lifecycle journal is the daemon-owned durable state seam. Captures
    // are kept in memory for the active bounded wave and mirrored to the
    // existing resource store when a later resume/materialization step needs
    // them; they are never embedded in queue state.
    std::shared_ptr<common_learning_lifecycle_store> lifecycle_store;
    // Alternate host transport uses the same prepared arm and finalization
    // contracts. A deterministic host can exercise daemon orchestration
    // without a local model; production leaves this unset.
    std::function<bool(const common_agent_server_flydelta_binding &,
        const common_flydelta_arm_batch_request &, common_flydelta_arm_batch_result &, std::string &)>
        run_prepared_batch;
    std::mutex capture_mutex;
    std::unordered_map<std::string, std::shared_ptr<const common_flydelta_hidden_state_capture>> captures;
    mutable std::mutex composed_direction_mutex;
    std::unordered_map<std::string, std::vector<common_flydelta_basis_direction>> composed_directions;
    mutable std::mutex factorized_direction_mutex;
    std::unordered_map<std::string, daemon_flydelta_factorized_direction> factorized_directions;
    // Optional host-owned materialization seams for the decision-margin
    // challenger. They remain empty for hosts that do not expose a verified
    // decision pair or output-head rows; the ordinary synthesis path is then
    // unchanged.
    common_flydelta_decision_pair_provider resolve_decision_pair;
    common_flydelta_output_head_row_resolver resolve_output_head_row;
    std::mutex orchestration_mutex;
    std::unordered_map<std::string,
        std::pair<common_flydelta_experiment_plan, common_flydelta_utility_history>> orchestration_states;
    std::unordered_map<std::string, std::string> bootstrap_state_by_orchestration_ref;
    std::unordered_map<std::string, std::string> bootstrap_state_by_continuation;
    // These are installed from the same durable lifecycle callbacks that
    // serve ordinary worker resumes. Concept capture uses them only to locate
    // WHERE; it never creates a second state store or search policy.
    std::function<bool(
            const std::string &, common_flydelta_bootstrap_zoom_state &,
            std::string &)> resolve_bootstrap_zoom_state;
    std::function<bool(
            const common_flydelta_experiment_job &, const std::string &,
            common_flydelta_bootstrap_zoom_state &, std::string &)>
        resolve_bootstrap_zoom_state_for_job;
    std::function<bool(
            const std::string &, common_flydelta_representation_augmentation_state &,
            std::string &)> resolve_representation_augmentation_state;
    std::function<bool(
            const common_flydelta_experiment_job &, const std::string &,
            common_flydelta_representation_augmentation_state &, std::string &)>
        resolve_representation_augmentation_state_for_job;
    std::function<bool(
            const std::string &, common_flydelta_experiment_plan &,
            common_flydelta_utility_history &, std::string &)> resolve_search_orchestration_state;
    std::function<bool(
            const common_flydelta_experiment_job &, const std::string &,
            common_flydelta_experiment_plan &, common_flydelta_utility_history &,
        std::string &)> resolve_search_orchestration_state_for_job;
};

bool daemon_flydelta_load_dose_calibration(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_fixture & fixture, int32_t layer_index,
        std::string & calibration_ref, common_flydelta_coefficient_search_config & config,
        std::string & content_fingerprint, std::string & error);

struct daemon_flydelta_concept_relation_material {
    common_flydelta_teaching_relation relation;
    // The relation's stored URI can differ from its original semantic id.
    std::string relation_resource_ref;
    std::string semantic_anchor;
    int32_t layer_index = -1;
    std::string parent_surface_ref;
    uint64_t parent_surface_revision = 0;
    float parent_evidence_rank = 0.0f;
    std::string capture_set_ref;
    common_flydelta_teaching_material_identity capture_identity;
};

struct daemon_flydelta_concept_target {
    int32_t layer_index = -1;
    std::vector<uint32_t> local_layers;
    std::string parent_surface_ref;
    uint64_t parent_surface_revision = 0;
    float parent_evidence_rank = 0.0f;
};

struct daemon_flydelta_augmentation_donor_material {
    common_flydelta_representation_donor_candidate candidate;
    std::string target_context_ref;
    std::string donor_context_ref;
    std::string fixture_ref;
    int32_t layer_index = -1;
    common_flydelta_representation_donor_qualification qualification;
    std::string target_capture_ref;
    std::string donor_capture_ref;
    common_flydelta_representation_latent_delta latent;
};

struct daemon_flydelta_augmentation_material {
    std::string state_ref;
    std::string parent_direction_ref;
    std::vector<daemon_flydelta_augmentation_donor_material> donors;
    std::string selected_control_ref;
};

std::shared_ptr<daemon_flydelta_resource_provider>
daemon_flydelta_provider_for_scope(
        const std::shared_ptr<daemon_flydelta_resource_provider> & source,
        const common_agent_scope & scope);

// Canonical identity of the actual resident execution surface. New resources
// use this producer; historical captures are never relabelled.
bool daemon_flydelta_execution_identity(
        const daemon_options & options,
        const std::shared_ptr<common_agent_server_context_host> & host,
        common_flydelta_teaching_material_identity & identity, std::string & error);

bool daemon_flydelta_lifecycle_record_matches_scope(
        const common_learning_lifecycle_record & record,
        const common_agent_scope & scope);

bool daemon_flydelta_read_json(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        json & parsed,
        std::string & error);
bool daemon_flydelta_read_json_bounded(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        size_t max_bytes,
        json & parsed,
        std::string & error);

struct daemon_flydelta_concept_relation_material;



bool daemon_flydelta_parse_teaching_origin(
        const std::string & value,
        common_flydelta_teaching_origin & origin);

json daemon_flydelta_teaching_relation_json(
        const common_flydelta_teaching_relation & relation);

bool daemon_flydelta_persist_teaching_relation(
        agent_resource_store * resources,
        const agent_resource_read_authority & authority,
        const common_flydelta_teaching_relation & relation,
        common_flydelta_teaching_relation & persisted_relation,
        std::string & error, const json * learning_source = nullptr);

bool daemon_flydelta_parse_teaching_relation(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        daemon_flydelta_concept_relation_material & material,
        std::string & error, bool * source_invalid = nullptr);



bool daemon_flydelta_parse_context(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        common_agent_generation_request & request,
        std::string & error,
        std::vector<common_chat_tool> * verification_tools = nullptr);

bool daemon_flydelta_parse_directions(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        std::vector<common_flydelta_basis_direction> & directions,
        std::string & error);

bool daemon_flydelta_parse_behavior_delta(
        const daemon_flydelta_resource_provider & provider,
        const std::string & reference,
        common_flydelta_behavior_delta & delta,
        common_flydelta_intervention_credit & credit,
        std::string & error);

bool daemon_flydelta_prepare_arm(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_arm_request & arm,
        common_agent_generation_request & request,
        std::string & error);

bool daemon_flydelta_score_teacher_forced_margin_batch(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::vector<common_flydelta_arm_request> & arms,
        const std::vector<common_agent_generation_request> & contexts,
        common_agent_inference & scorer,
        std::vector<common_flydelta_decision_margin> & margins,
        std::string & error);

bool daemon_flydelta_put_json_resource(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & name,
        const std::string & purpose,
        const std::string & parent_uri,
        const std::string & text,
        std::string & reference,
        std::string & error);

json daemon_flydelta_capture_json(
        const common_flydelta_hidden_state_capture & capture);

bool daemon_flydelta_capture_from_json(
        const json & value,
        common_flydelta_hidden_state_capture & capture,
        std::string & error);

bool daemon_flydelta_load_persisted_capture(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & arm_id,
        std::shared_ptr<const common_flydelta_hidden_state_capture> & capture);

bool daemon_flydelta_capture_layer(
        const common_flydelta_hidden_state_capture & capture,
        int32_t layer_index,
        std::vector<float> & values,
        std::string & error);

bool daemon_flydelta_resolve_concept_target(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        daemon_flydelta_concept_target & target,
        std::string & error);

bool daemon_flydelta_persist_capture(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & arm_id,
        const std::shared_ptr<const common_flydelta_hidden_state_capture> & capture,
        std::string & reference,
        std::string & error);

bool daemon_flydelta_persist_positive_capture(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_teaching_material_group & group,
        const daemon_flydelta_concept_relation_material & material,
        const common_flydelta_arm_result & result,
        const common_flydelta_hidden_state_capture & capture,
        std::string & reference, std::string & error);

bool daemon_flydelta_persist_concept_trajectory(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const daemon_flydelta_concept_relation_material & material,
        const std::string & group_ref,
        const std::string & job_id,
        const std::string & baseline_capture_ref,
        const std::string & conditioned_capture_ref,
        const std::string & control_capture_ref,
        const common_flydelta_hidden_state_capture & baseline,
        const common_flydelta_hidden_state_capture & conditioned,
        const common_flydelta_hidden_state_capture & control,
        bool conditioned_host_verified,
        bool negative_host_verified,
        const std::string & negative_violation_kind,
        const std::vector<std::string> & negative_violation_dimensions,
        std::string & trajectory_ref,
        std::string & error);

bool daemon_flydelta_verify_generation(
        const common_flydelta_oracle_registry & oracle_registry,
        const json & fixture,
        const std::string & generated,
        bool & verifier_known,
        bool & passed,
        std::string & observed_summary,
        std::string & expected_summary,
        std::string & verifier_reason,
        std::string & violation_code,
        std::string & violation_kind,
        std::vector<std::string> & violation_dimensions,
        common_flydelta_semantic_progress_observation & progress_observation,
        std::string & error,
        const std::vector<common_chat_tool> & model_tools = {});

bool daemon_flydelta_arm_semantic_passed(const common_flydelta_arm_result & result);

common_flydelta_counterfactual_outcome daemon_flydelta_classify_arm_pair(
    const common_flydelta_arm_result & baseline, const common_flydelta_arm_result & candidate);

void daemon_flydelta_record_arm_observations(
        common_flydelta_intervention_region_trial & trial,
        const common_flydelta_arm_result & candidate,
        const common_flydelta_arm_result * baseline = nullptr);

bool daemon_flydelta_finalize_arm(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_arm_request & arm,
        const common_agent_generation_result & generation,
        common_flydelta_arm_result & result,
        std::string & error);

bool daemon_flydelta_execute_batch(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_arm_batch_request & request,
        common_flydelta_arm_batch_result & result,
        std::string & error);

// Host-only admission producer. The evaluation context supplies actual
// baseline/Oracle/WHERE references; no behavioral outcome is constructed.
bool daemon_flydelta_admit_concept_experiment(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const std::filesystem::path & queue_root,
        const common_flydelta_experiment_queue_limits & limits,
        common_flydelta_experiment_job evaluation_context,
        common_flydelta_teaching_material_mode mode,
        common_flydelta_experiment_collection_result & result, std::string & error);
bool daemon_flydelta_validate_concept_admission(
        const daemon_flydelta_resource_provider & provider,
        const common_flydelta_experiment_job & job, std::string & error);

bool daemon_flydelta_run_concept_capture(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        std::vector<std::string> & trajectory_refs,
        std::string & error);

bool daemon_flydelta_run_concept_synthesis(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_concept_candidate> & candidates,
        std::string & error, std::string * localization_assessment_ref = nullptr);

bool daemon_flydelta_run_decision_margin_challenger(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_direction_candidate> & candidates,
        std::string & error);

std::shared_ptr<daemon_flydelta_resource_provider> daemon_flydelta_make_resource_provider(
        const daemon_options & options,
        const std::shared_ptr<common_agent_server_context_host> & host,
        agent_resource_store * resources,
        const std::shared_ptr<common_flydelta_teaching_material_runtime> & teaching_material_runtime,
        std::shared_ptr<common_learning_lifecycle_store> lifecycle_store,
        std::string & error);

bool daemon_flydelta_register_evaluator(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        common_flydelta_evaluator_config & config,
        common_flydelta_evaluator_callbacks & callbacks, std::string & error);

void daemon_flydelta_bind_execution_callbacks(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::shared_ptr<common_flydelta_teaching_material_runtime> & teaching_material_runtime,
        common_agent_server_flydelta_binding & binding);

bool daemon_flydelta_capture_for_arm(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & arm_id,
        std::shared_ptr<const common_flydelta_hidden_state_capture> & capture);

bool daemon_flydelta_diagnostics_for_arm(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const std::string & baseline_arm_id,
        const common_flydelta_arm_request & arm,
        uint32_t layer,
        common_flydelta_representation_diagnostics & diagnostics,
        std::string & error);

bool daemon_flydelta_run_bootstrap_zoom_slice(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_bootstrap_zoom_state & resume,
        common_flydelta_search_pipeline_result & output,
        common_flydelta_bootstrap_zoom_state & next,
        std::string & error);

bool daemon_flydelta_run_search_pipeline(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_search_pipeline_config & config,
        common_flydelta_search_pipeline_result & result,
        std::string & error);

bool daemon_flydelta_register_composed_directions(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & source_ref,
        std::vector<common_flydelta_basis_direction> directions,
        const std::string & derivation,
        std::string & reference,
        std::string & error, const json & localization = json::object(),
        const json & synthesis = json::object());

bool daemon_flydelta_resolve_concept_layer_family(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_basis_direction> & directions,
        uint32_t & origin_layer, std::string & error);

bool daemon_flydelta_register_composed_direction(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & source_ref,
        const common_flydelta_low_rank_basis & basis,
        const std::vector<float> & coefficients,
        std::string & reference,
        std::string & error);

inline bool daemon_flydelta_factorized_wave_eligible(
        const common_flydelta_experiment_phase phase, const size_t arm_count) {
    return phase == common_flydelta_experiment_phase::deep_controls && arm_count >= 2;
}

bool daemon_flydelta_run_coefficient_arm_batch(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_experiment_fixture & fixture,
        const common_flydelta_low_rank_basis & basis,
        const std::vector<std::vector<float>> & coefficients,
        const bool apply_overlay,
        std::vector<common_flydelta_counterfactual_trial> & trials,
        std::vector<common_flydelta_decision_margin> & margins,
        std::vector<common_flydelta_representation_diagnostics> & geometries,
        std::vector<bool> & geometry_available,
        std::string & error,
        const bool full_execution = true,
        const std::string & wave_suffix = {},
        const common_flydelta_experiment_phase phase = common_flydelta_experiment_phase::bootstrap,
        const common_flydelta_coefficient_search_strategy strategy =
            common_flydelta_coefficient_search_strategy::coordinate,
        common_flydelta_search_execution_budget * execution_budget = nullptr);

bool daemon_flydelta_resolve_evidence_direction_candidates(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const int32_t layer_index,
        const size_t required_count,
        std::vector<common_flydelta_direction_candidate> & candidates,
        std::string & error);

bool daemon_flydelta_run_rank1_alpha_arm(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_experiment_fixture & fixture,
        const uint32_t layer_index,
        const float scale,
        const bool apply_overlay,
        const size_t proposal_index,
        const bool full_execution,
        common_flydelta_counterfactual_trial & trial,
        common_flydelta_decision_margin & margin,
        common_flydelta_representation_diagnostics & geometry,
        bool & geometry_available,
        std::string & arm_id,
        std::string & error);

bool daemon_flydelta_run_adaptive_alpha_slice(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_bootstrap_zoom_state & resume,
        common_flydelta_search_pipeline_result & output,
        common_flydelta_bootstrap_zoom_state & next,
        std::string & error);

bool daemon_flydelta_run_orthogonal_slice(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_bootstrap_zoom_state & resume,
        common_flydelta_search_pipeline_result & output,
        common_flydelta_bootstrap_zoom_state & next,
        std::string & error);

bool daemon_flydelta_run_post_bootstrap_slice(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_experiment_plan & plan,
        common_flydelta_search_pipeline_result & output,
        std::string & error);

bool daemon_flydelta_parse_augmentation_donor(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & reference,
        const common_flydelta_representation_augmentation_state & state,
        const common_flydelta_experiment_job & job,
        daemon_flydelta_augmentation_donor_material & material,
        std::string & error);

json daemon_flydelta_augmentation_material_json(
        const daemon_flydelta_augmentation_material & material);

bool daemon_flydelta_augmentation_material_from_json(
        const json & value,
        daemon_flydelta_augmentation_material & material,
        std::string & error);

bool daemon_flydelta_load_augmentation_material(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & state_ref,
        daemon_flydelta_augmentation_material & material,
        std::string & error);

bool daemon_flydelta_persist_augmentation_material(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const daemon_flydelta_augmentation_material & material,
        std::string & error);

bool daemon_flydelta_capture_from_reference(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & reference,
        std::shared_ptr<const common_flydelta_hidden_state_capture> & capture,
        std::string & error);

bool daemon_flydelta_augmentation_seed_result(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_representation_augmentation_state & state,
        common_flydelta_search_pipeline_result & result,
        std::string & error);

bool daemon_flydelta_capture_augmentation_pair(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        daemon_flydelta_augmentation_donor_material & material,
        std::string & error);

bool daemon_flydelta_capture_from_reference(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const std::string & reference,
        std::shared_ptr<const common_flydelta_hidden_state_capture> & capture,
        std::string & error);

bool daemon_flydelta_run_donor_capture(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_capture_manifest> & manifests,
        std::string & error);

bool daemon_flydelta_run_donor_capture(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_capture_manifest> & manifests,
        std::string & error);

bool daemon_flydelta_run_representation_augmentation(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        const common_flydelta_search_pipeline_config & pipeline_config,
        const common_flydelta_representation_augmentation_state * resume,
        common_flydelta_search_pipeline_result & result,
        common_flydelta_representation_augmentation_state & next,
        std::string & error);

bool daemon_flydelta_run_counterfactual(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        std::vector<common_flydelta_counterfactual_report> & reports,
        std::string & error);

bool daemon_flydelta_run_causal_diagnostic(
        std::shared_ptr<daemon_flydelta_resource_provider> provider,
        const common_flydelta_experiment_job & job,
        common_flydelta_causal_diagnostic_report & report,
        std::string & error);

bool daemon_flydelta_run_evaluation(
        const std::shared_ptr<daemon_flydelta_resource_provider> & provider,
        const common_flydelta_experiment_job & job,
        common_flydelta_evaluation_report & report,
        std::vector<common_flydelta_evaluation_fixture_result> & fixture_results,
        std::string & error);

} // namespace agent_daemon_flydelta_internal
