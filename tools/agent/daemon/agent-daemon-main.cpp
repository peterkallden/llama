#include "../mcp/agent-mcp-library-skills.h"
#include "tools/agent/host/agent-project-source-bindings.h"
#include "agent-daemon-adapter.h"
#include "agent-daemon-dispatcher.h"
#include "agent-daemon-tcp.h"
#include "agent-daemon-unix.h"
#include "../code/agent-clangd-provider.h"
#include "../mcp/agent-mcp-http-server.h"
#include "../host/agent-host-config.h"
#include "agent/agent-inbound-contract.h"
#include "agent/adaptation/flydelta/flydelta-collection.h"
#include "agent/adaptation/flydelta/flydelta-candidate-lifecycle.h"
#include "agent/adaptation/flydelta/flydelta-evaluator.h"
#include "agent/adaptation/flydelta/flydelta-worker-commit.h"
#include "hash/hash.h"

#include "log.h"

#include <memory>
#include <thread>
#include <atomic>
#include <algorithm>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <ctime>
#include <vector>
#include <optional>
#include <exception>

namespace {

void refresh_daemon_clangd_provider(daemon_options & options) {
#ifdef LLAMA_AGENT_TOOLS_USE_CLANG
    if (!options.file_watch_service) options.file_watch_service = std::make_shared<agent_project_file_watch_service>();
    options.clangd_provider.reset();
    if (options.diagnostics.semantic_backend != "clangd" || options.repository_root.empty()) return;
    agent_clangd_session_config config{
        options.diagnostics.clangd_executable,
        options.repository_root,
        options.diagnostics.compile_commands,
        options.diagnostics.semantic_request_timeout_ms,
        1000};
    config.compile_commands_source = options.diagnostics.compile_commands_source;
    config.compile_commands_destination = options.diagnostics.compile_commands_destination;
    config.file_watch_service = options.file_watch_service;
    options.clangd_provider = std::make_shared<agent_clangd_code_provider>(std::move(config));
#else
    (void) options;
#endif
}

bool daemon_clangd_configuration_changed(const daemon_options & a, const daemon_options & b) {
    return a.repository_root != b.repository_root ||
        a.diagnostics.semantic_backend != b.diagnostics.semantic_backend ||
        a.diagnostics.clangd_executable != b.diagnostics.clangd_executable ||
        a.diagnostics.compile_commands != b.diagnostics.compile_commands ||
        a.diagnostics.compile_commands_source != b.diagnostics.compile_commands_source ||
        a.diagnostics.compile_commands_destination != b.diagnostics.compile_commands_destination ||
        a.diagnostics.semantic_request_timeout_ms != b.diagnostics.semantic_request_timeout_ms;
}

bool read_optional_inbound_limit(
        const agent_mcp_json & arguments,
        const char * name,
        std::optional<int> & value,
        std::string & error) {
    if (!arguments.contains(name)) return true;
    if (!arguments.at(name).is_number_integer()) {
        error = std::string(name) + " must be an integer";
        return false;
    }
    const int parsed = arguments.at(name).get<int>();
    if (parsed < 0) {
        error = std::string(name) + " must be non-negative";
        return false;
    }
    value = parsed;
    return true;
}

bool resolve_inbound_deliberation_policy(
        const common_agent_inbound_request & inbound,
        const daemon_options & options,
        common_agent_deliberation_policy & policy,
        std::string & error) {
    if (!resolve_common_agent_deliberation_policy(
            inbound.thinking_request, policy, error)) {
        return false;
    }

    if (inbound.limits.max_reflection_rounds.has_value()) {
        policy.max_reflection_rounds = *inbound.limits.max_reflection_rounds;
    }
    if (inbound.limits.max_plan_revisions.has_value()) {
        policy.max_plan_revisions = *inbound.limits.max_plan_revisions;
    }
    if (inbound.limits.max_research_iterations.has_value()) {
        policy.max_research_iterations = *inbound.limits.max_research_iterations;
    }
    if (inbound.limits.max_tool_rounds.has_value()) {
        policy.max_tool_rounds = *inbound.limits.max_tool_rounds;
    }

    if (options.max_reflection_rounds > 0 &&
            policy.max_reflection_rounds > options.max_reflection_rounds) {
        error = "inbound max_reflection_rounds exceeds host limit";
        return false;
    }
    if (options.max_plan_revisions > 0 &&
            policy.max_plan_revisions > options.max_plan_revisions) {
        error = "inbound max_plan_revisions exceeds host limit";
        return false;
    }
    if (options.max_research_iterations > 0 &&
            policy.max_research_iterations > options.max_research_iterations) {
        error = "inbound max_research_iterations exceeds host limit";
        return false;
    }
    if (options.max_tool_rounds > 0) {
        if (policy.max_tool_rounds > options.max_tool_rounds) {
            error = "inbound max_tool_rounds exceeds host limit";
            return false;
        }
    }
    error.clear();
    return true;
}

bool build_inbound_mcp_authenticator(
        const daemon_options & options,
    std::shared_ptr<const agent_mcp_authenticator> & authenticator,
    std::string & error) {
    authenticator.reset();
    if (options.http_authorization_mode == "jwt") {
        agent_mcp_jwt_authenticator_options jwt_options;
        jwt_options.issuer = options.http_jwt_issuer;
        jwt_options.audience = options.http_jwt_audience;
        jwt_options.jwks_uri = options.http_jwt_jwks_uri;
        jwt_options.allowed_algorithms = options.http_jwt_allowed_algorithms;
        jwt_options.required_scopes = options.http_jwt_required_scopes;
        jwt_options.policy_template = {
            "jwt-caller",
            options.http_jwt_audience,
            "local",
            "",
            options.http_jwt_tool_profile,
            options.http_jwt_allowed_tools,
            options.http_jwt_allow_writes,
            options.http_jwt_allow_admin,
            options.http_jwt_allow_project_selection,
        };
        authenticator = std::make_shared<agent_mcp_jwt_authenticator>(std::move(jwt_options));
        error.clear();
        return true;
    }
    if (options.http_token_profiles.empty()) {
        error.clear();
        return true;
    }

    auto next = std::make_shared<agent_mcp_opaque_token_authenticator>();
    for (const auto & configured : options.http_token_profiles) {
        const char * token = std::getenv(configured.token_env.c_str());
        if (token == nullptr || *token == '\0') {
            error = "HTTP bearer token environment variable is empty: " + configured.token_env;
            return false;
        }
        agent_mcp_caller_policy policy{
            configured.id,
            configured.audience,
            configured.namespace_id,
            configured.project_id,
            configured.tool_profile,
            configured.allowed_tools,
            configured.allow_writes,
            configured.allow_admin,
            configured.allow_project_selection,
        };
        if (!next->register_token(token, std::move(policy), error)) {
            return false;
        }
    }
    authenticator = std::move(next);
    error.clear();
    return true;
}

bool inbound_token_profiles_equal(
        const std::vector<agent_host_mcp_inbound_token_config> & left,
        const std::vector<agent_host_mcp_inbound_token_config> & right) {
    if (left.size() != right.size()) return false;
    for (size_t i = 0; i < left.size(); ++i) {
        const auto & a = left[i];
        const auto & b = right[i];
        if (a.id != b.id || a.token_env != b.token_env || a.audience != b.audience ||
                a.namespace_id != b.namespace_id || a.project_id != b.project_id ||
                a.tool_profile != b.tool_profile || a.allowed_tools != b.allowed_tools ||
                a.allow_writes != b.allow_writes || a.allow_admin != b.allow_admin ||
                a.allow_project_selection != b.allow_project_selection) {
            return false;
        }
    }
    return true;
}

bool inbound_auth_configuration_equal(
        const daemon_options & left,
        const daemon_options & right) {
    return left.http_authorization_mode == right.http_authorization_mode &&
        inbound_token_profiles_equal(left.http_token_profiles, right.http_token_profiles) &&
        left.http_jwt_issuer == right.http_jwt_issuer &&
        left.http_jwt_audience == right.http_jwt_audience &&
        left.http_jwt_jwks_uri == right.http_jwt_jwks_uri &&
        left.http_jwt_allowed_algorithms == right.http_jwt_allowed_algorithms &&
        left.http_jwt_required_scopes == right.http_jwt_required_scopes &&
        left.http_jwt_tool_profile == right.http_jwt_tool_profile &&
        left.http_jwt_allowed_tools == right.http_jwt_allowed_tools &&
        left.http_jwt_allow_writes == right.http_jwt_allow_writes &&
        left.http_jwt_allow_admin == right.http_jwt_allow_admin &&
        left.http_jwt_allow_project_selection == right.http_jwt_allow_project_selection;
}

bool tool_profile_equal(const common_tool_profile & left, const common_tool_profile & right) {
    if (left.id != right.id || left.description != right.description ||
            left.enabled != right.enabled ||
            left.include_capabilities != right.include_capabilities ||
            left.exclude_capabilities != right.exclude_capabilities ||
            left.allow_network != right.allow_network ||
            left.allow_policy_gated_writes != right.allow_policy_gated_writes ||
            left.members.size() != right.members.size()) {
        return false;
    }
    for (size_t i = 0; i < left.members.size(); ++i) {
        const auto & a = left.members[i];
        const auto & b = right.members[i];
        if (a.tool_name != b.tool_name || a.tool_version != b.tool_version ||
                a.enabled != b.enabled || a.config_override_json != b.config_override_json) {
            return false;
        }
    }
    return true;
}

bool tool_profiles_equal(
        const std::map<std::string, common_tool_profile> & left,
        const std::map<std::string, common_tool_profile> & right) {
    if (left.size() != right.size()) return false;
    for (const auto & [id, profile] : left) {
        const auto next = right.find(id);
        if (next == right.end() || !tool_profile_equal(profile, next->second)) return false;
    }
    return true;
}

bool tool_capabilities_equal(
        const std::map<std::string, std::vector<std::string>> & left,
        const std::map<std::string, std::vector<std::string>> & right) {
    return left == right;
}

bool configured_profile_allows_policy_gated_writes(const daemon_options & options) {
    common_tool_profile_snapshot snapshot;
    std::string error;
    if (!resolve_common_tool_profile_snapshot(
            options.tool_profile, options.tool_capabilities, options.tool_profiles,
            snapshot, error)) {
        return false;
    }
    return snapshot.allow_policy_gated_writes.value_or(false);
}

} // namespace

int main(int argc, char ** argv) {
    agent_project_source_index_lifetime source_index_lifetime;
    daemon_options options;
    if (!parse_agent_daemon_args(argc, argv, options)) {
        print_agent_daemon_usage(argv[0]);
        return 2;
    }
    refresh_daemon_clangd_provider(options);
    common_log_set_verbosity_thold(LOG_LEVEL_WARN);

    std::string error;
    // Ownership outlives runtime, dispatcher, callbacks and listener threads.
    // Acquire before opening any host store used by FlyDelta recovery/writers.
    std::shared_ptr<common_flydelta_queue_owner> flydelta_queue_owner;
    if (options.adaptation_flydelta_enabled) {
        if (options.adaptation_flydelta_lifecycle_path.empty()) {
            std::fprintf(stderr, "FlyDelta workers require a persistent lifecycle_path for queue recovery\n");
            return 2;
        }
        flydelta_queue_owner = common_flydelta_acquire_queue_owner(options.adaptation_flydelta_queue_path, error);
        if (!flydelta_queue_owner) {
            std::fprintf(stderr, "FlyDelta queue startup rejected: %s\n", error.c_str());
            return 2;
        }
        if (options.adaptation_flydelta_lifecycle_backend == "jsonl") {
            common_learning_jsonl_lifecycle_store journal;
            if (!journal.open(options.adaptation_flydelta_lifecycle_path, error, true)) {
                std::fprintf(stderr, "failed to reconcile FlyDelta lifecycle journal: %s\n", error.c_str());
                return 2;
            }
        }
    }
    common_agent_daemon_runtime runtime;
    if (!initialize_agent_daemon_environment(options, runtime, error)) {
        std::fprintf(stderr, "failed to initialize daemon environment: %s\n", error.c_str());
        return 2;
    }
    common_memory_store * catalog_memory_store = runtime.memory_store.get();
    common_plan_store * catalog_plan_store = runtime.plan_store.get();
    agent_resource_store * catalog_resource_store = runtime.resource_store.get();
    common_agent_data_store * catalog_data_store = runtime.data_store.get();
    common_semi_oracle_store * catalog_semi_oracle_store = runtime.semi_oracle_store.get();
    common_learning_lifecycle_store * catalog_lifecycle_store = runtime.flydelta_review_lifecycle_store.get();
    auto build_http_tool_catalog = [catalog_memory_store, catalog_plan_store, catalog_resource_store,
            catalog_data_store, catalog_semi_oracle_store, catalog_lifecycle_store](
            const daemon_options & catalog_options,
            agent_mcp_server_tool_registry & registry,
            std::string & catalog_error) {
        common_agent_runtime_session_host_turn_request catalog_request;
        catalog_request.mode = common_agent_runtime_host_mode::chat;
        catalog_request.session_id = "daemon-http-catalog";
        catalog_request.namespace_id = "local";
        catalog_request.project_id = "llama-agent";
        catalog_request.turn_id = "daemon-http-catalog";
        catalog_request.memory_scope = common_memory_scope::session;
        catalog_request.plan_scope = common_plan_scope::turn;
        common_agent_runtime_tooling catalog_tooling;
        if (!resolve_agent_daemon_tooling(
                catalog_options,
                nullptr,
                catalog_request,
                *catalog_memory_store,
                *catalog_plan_store,
                catalog_resource_store,
                catalog_tooling,
                catalog_error,
                catalog_data_store,
                std::nullopt,
                catalog_semi_oracle_store,
                catalog_lifecycle_store)) {
            return false;
        }
        if (catalog_tooling.tool_view == nullptr) {
            catalog_error = "daemon HTTP catalog resolved no tool view";
            return false;
        }
        if (!agent_mcp_register_native_tool_view(
                catalog_tooling.tool_view->chat_tools(),
                [&tool_view = catalog_tooling.tool_view](const std::string & name) {
                    return tool_view->is_read_only(name);
                },
                [&tool_view = catalog_tooling.tool_view](const std::string & name) {
                    return tool_view->is_policy_gated(name);
                },
                registry,
                catalog_error)) {
            return false;
        }
        catalog_error.clear();
        return true;
    };
    auto config_version = std::make_shared<std::atomic<uint64_t>>(1);
    auto refresh_http_catalog = std::make_shared<std::function<bool(
        const daemon_options &, std::string &)>>();
    auto refresh_http_auth = std::make_shared<std::function<bool(
        const daemon_options &, std::string &)>>();
    const auto config_store = runtime.config_store;
    runtime.reload_config = [config_store, config_version, refresh_http_catalog, refresh_http_auth](
            const std::string & path,
            common_agent_daemon_reload_result & result,
            std::string & reload_error) {
        agent_host_config config;
        if (!load_agent_host_config(path, config, reload_error)) {
            return false;
        }
        const auto active_snapshot = config_store->snapshot();
        const daemon_options & options = *active_snapshot;
        daemon_options candidate = options;
        apply_agent_host_config_to_daemon_options(config, candidate);
        if (!candidate.repository_root.empty()) {
            std::error_code root_error;
            const auto canonical_root = std::filesystem::weakly_canonical(
                candidate.repository_root,
                root_error);
            if (root_error || !std::filesystem::is_directory(canonical_root, root_error)) {
                reload_error = "tools.repository_root must resolve to a directory";
                return false;
            }
            candidate.repository_root = canonical_root.string();
        }
        if (daemon_clangd_configuration_changed(candidate, options))
            refresh_daemon_clangd_provider(candidate);

        auto require_restart = [&](bool changed, const char * field) {
            if (changed) {
                result.restart_required.emplace_back(field);
            }
        };
        require_restart(candidate.bootstrap_package != options.bootstrap_package ||
            candidate.investigation.workflow_package != options.investigation.workflow_package ||
            common_agent_template_library_config_json(candidate.bootstrap_libraries) !=
                common_agent_template_library_config_json(options.bootstrap_libraries), "bootstrap.libraries");
        require_restart(candidate.model != options.model, "model.path");
        require_restart(candidate.model_profile != options.model_profile, "model.profile");
        require_restart(
            common_agent_model_catalog_to_json(candidate.model_catalog) !=
                common_agent_model_catalog_to_json(options.model_catalog),
            "models");
        require_restart(candidate.embedding_model != options.embedding_model, "model.embedding_model");
        require_restart(candidate.backend != options.backend, "stores.memory.backend");
        require_restart(candidate.memory_db != options.memory_db, "stores.memory.path");
        require_restart(candidate.plan_backend != options.plan_backend, "stores.plan.backend");
        require_restart(candidate.plan_db != options.plan_db, "stores.plan.path");
        require_restart(candidate.data_backend != options.data_backend, "stores.data.backend");
        require_restart(candidate.data_db != options.data_db, "stores.data.path");
        require_restart(candidate.resource_blob_backend != options.resource_blob_backend, "resources.blob_backend");
        require_restart(candidate.resource_blob_root != options.resource_blob_root, "resources.blob_root");
        require_restart(candidate.resource_metadata_backend != options.resource_metadata_backend, "resources.metadata_backend");
        require_restart(candidate.resource_metadata_db != options.resource_metadata_db, "resources.metadata_db");
        require_restart(candidate.queue_capacity != options.queue_capacity, "limits.queue_capacity");
        require_restart(candidate.worker_count != options.worker_count, "limits.worker_count");
        require_restart(candidate.adaptation_semi_oracle_outcome_guidance.mode != options.adaptation_semi_oracle_outcome_guidance.mode ||
            candidate.adaptation_semi_oracle_outcome_guidance.seed != options.adaptation_semi_oracle_outcome_guidance.seed ||
            candidate.adaptation_semi_oracle_outcome_guidance.max_history_evaluations != options.adaptation_semi_oracle_outcome_guidance.max_history_evaluations ||
            candidate.adaptation_semi_oracle_outcome_guidance.search_algorithm != options.adaptation_semi_oracle_outcome_guidance.search_algorithm ||
            candidate.adaptation_semi_oracle_outcome_guidance.suboptimality_bound != options.adaptation_semi_oracle_outcome_guidance.suboptimality_bound ||
            candidate.adaptation_semi_oracle_outcome_guidance.sampling_policy != options.adaptation_semi_oracle_outcome_guidance.sampling_policy ||
            candidate.adaptation_semi_oracle_outcome_guidance.exact_history_order != options.adaptation_semi_oracle_outcome_guidance.exact_history_order,
            "runtime.adaptation.semi_oracle");
        require_restart(
            candidate.adaptation_flydelta_enabled != options.adaptation_flydelta_enabled ||
            candidate.adaptation_flydelta_worker_count != options.adaptation_flydelta_worker_count ||
            candidate.adaptation_flydelta_queue_path != options.adaptation_flydelta_queue_path ||
            candidate.adaptation_flydelta_batch_mode != options.adaptation_flydelta_batch_mode ||
            candidate.adaptation_flydelta_dose_mode != options.adaptation_flydelta_dose_mode ||
            candidate.adaptation_flydelta_dose_calibration_ref != options.adaptation_flydelta_dose_calibration_ref ||
            candidate.adaptation_flydelta_search_model_call_budget != options.adaptation_flydelta_search_model_call_budget ||
            candidate.adaptation_flydelta_batch_parallelism != options.adaptation_flydelta_batch_parallelism ||
            candidate.adaptation_flydelta_capture_candidates != options.adaptation_flydelta_capture_candidates ||
            candidate.adaptation_flydelta_lifecycle_backend != options.adaptation_flydelta_lifecycle_backend ||
            candidate.adaptation_flydelta_lifecycle_path != options.adaptation_flydelta_lifecycle_path ||
            candidate.adaptation_flydelta_outcome_guidance.mode != options.adaptation_flydelta_outcome_guidance.mode ||
            candidate.adaptation_flydelta_outcome_guidance.seed != options.adaptation_flydelta_outcome_guidance.seed ||
            candidate.adaptation_flydelta_outcome_guidance.harm_penalty != options.adaptation_flydelta_outcome_guidance.harm_penalty ||
            candidate.adaptation_flydelta_outcome_guidance.progress_reward != options.adaptation_flydelta_outcome_guidance.progress_reward ||
            candidate.adaptation_flydelta_outcome_guidance.min_backoff_groups != options.adaptation_flydelta_outcome_guidance.min_backoff_groups ||
            candidate.adaptation_flydelta_outcome_guidance.max_prior_strength != options.adaptation_flydelta_outcome_guidance.max_prior_strength ||
            candidate.adaptation_flydelta_outcome_guidance.projection_cache_bytes != options.adaptation_flydelta_outcome_guidance.projection_cache_bytes ||
            candidate.adaptation_flydelta_outcome_guidance.matched_evaluation != options.adaptation_flydelta_outcome_guidance.matched_evaluation ||
            candidate.adaptation_flydelta_outcome_guidance.matched_max_arms != options.adaptation_flydelta_outcome_guidance.matched_max_arms ||
            candidate.adaptation_flydelta_teacher_scoring_backend != options.adaptation_flydelta_teacher_scoring_backend ||
            candidate.adaptation_flydelta_model_profile_fingerprint != options.adaptation_flydelta_model_profile_fingerprint ||
            candidate.adaptation_flydelta_capture_layout_revision != options.adaptation_flydelta_capture_layout_revision ||
            candidate.adaptation_flydelta_max_capture_candidates != options.adaptation_flydelta_max_capture_candidates,
            "runtime.adaptation.flydelta");
        require_restart(
            candidate.adaptation_outcome_guidance_generalization.tool_family_backoff !=
                options.adaptation_outcome_guidance_generalization.tool_family_backoff ||
            candidate.adaptation_outcome_guidance_generalization.project_history !=
                options.adaptation_outcome_guidance_generalization.project_history ||
            candidate.adaptation_outcome_guidance_generalization.tool_families !=
                options.adaptation_outcome_guidance_generalization.tool_families,
            "runtime.adaptation.outcome_guidance.generalization");
        require_restart(candidate.inference_max_active != options.inference_max_active, "limits.inference_max_active");
        require_restart(candidate.http_enabled != options.http_enabled, "mcp.inbound.enabled");
        require_restart(candidate.http_listen_address != options.http_listen_address, "mcp.inbound.listen");
        require_restart(candidate.http_port != options.http_port, "mcp.inbound.port");
        require_restart(candidate.http_path != options.http_path, "mcp.inbound.path");
        require_restart(candidate.http_allowed_origin != options.http_allowed_origin, "mcp.inbound.allowed_origin");
        require_restart(candidate.default_mode != options.default_mode, "runtime.default_mode");
        require_restart(candidate.n_predict != options.n_predict, "runtime.n_predict");
        require_restart(candidate.n_threads != options.n_threads, "runtime.n_threads");
        require_restart(candidate.n_gpu_layers != options.n_gpu_layers, "runtime.n_gpu_layers");
        require_restart(candidate.max_continuations != options.max_continuations, "limits.max_continuations");
        require_restart(candidate.thinking_mode != options.thinking_mode, "runtime.thinking_mode");
        require_restart(candidate.max_reflection_rounds != options.max_reflection_rounds, "runtime.max_reflection_rounds");
        require_restart(candidate.max_plan_revisions != options.max_plan_revisions, "runtime.max_plan_revisions");
        require_restart(candidate.max_research_iterations != options.max_research_iterations, "runtime.max_research_iterations");
        require_restart(candidate.memory_learn != options.memory_learn, "runtime.memory_learn");
        require_restart(candidate.agent_plan != options.agent_plan, "runtime.agent_plan");
        require_restart(candidate.tool_profile != options.tool_profile, "tools.profile");
        require_restart(!tool_capabilities_equal(candidate.tool_capabilities, options.tool_capabilities),
            "tools.capabilities");
        require_restart(candidate.tool_family_descriptions != options.tool_family_descriptions,
            "tools.families");
        require_restart(!tool_profiles_equal(candidate.tool_profiles, options.tool_profiles),
            "tools.profiles");
        auto provider_equal = [](const auto & a, const auto & b) {
            return a.id == b.id && a.enabled == b.enabled && a.required == b.required &&
                a.type == b.type && a.transport == b.transport &&
                a.command == b.command && a.url == b.url &&
                a.auth.type == b.auth.type && a.auth.scheme == b.auth.scheme &&
                a.auth.token_url == b.auth.token_url && a.auth.scopes == b.auth.scopes &&
                a.auth.token_env == b.auth.token_env &&
                a.auth.username_env == b.auth.username_env &&
                a.auth.password_env == b.auth.password_env &&
                a.auth.client_id_env == b.auth.client_id_env &&
                a.auth.client_secret_env == b.auth.client_secret_env &&
                a.auth.client_cert_path_env == b.auth.client_cert_path_env &&
                a.auth.client_key_path_env == b.auth.client_key_path_env &&
                a.auth.ca_cert_path_env == b.auth.ca_cert_path_env &&
                a.allowed_tools == b.allowed_tools &&
                a.read_only_tools == b.read_only_tools &&
                a.connect_timeout_ms == b.connect_timeout_ms &&
                a.request_timeout_ms == b.request_timeout_ms &&
                a.shutdown_timeout_ms == b.shutdown_timeout_ms &&
                a.max_result_bytes == b.max_result_bytes &&
                a.prefix == b.prefix && a.server_name == b.server_name;
        };
        auto openapi_provider_equal = [](const auto & a, const auto & b) {
            if (a.operations.size() != b.operations.size()) return false;
            for (const auto & operation : a.operations) {
                const auto other = b.operations.find(operation.first);
                if (other == b.operations.end() ||
                        other->second.enabled != operation.second.enabled ||
                        other->second.access != operation.second.access) {
                    return false;
                }
            }
            return a.id == b.id && a.enabled == b.enabled && a.required == b.required &&
                a.type == b.type && a.spec_path == b.spec_path && a.base_url == b.base_url &&
                a.source_directory == b.source_directory &&
                a.prefix == b.prefix && a.additional_families == b.additional_families &&
                a.access == b.access && a.exposure == b.exposure &&
                a.auth.type == b.auth.type && a.auth.scheme == b.auth.scheme &&
                a.auth.token_url == b.auth.token_url && a.auth.scopes == b.auth.scopes &&
                a.auth.token_env == b.auth.token_env &&
                a.auth.username_env == b.auth.username_env &&
                a.auth.password_env == b.auth.password_env &&
                a.auth.client_id_env == b.auth.client_id_env &&
                a.auth.client_secret_env == b.auth.client_secret_env &&
                a.auth.client_cert_path_env == b.auth.client_cert_path_env &&
                a.auth.client_key_path_env == b.auth.client_key_path_env &&
                a.auth.ca_cert_path_env == b.auth.ca_cert_path_env &&
                a.allow_private_network == b.allow_private_network &&
                a.connect_timeout_ms == b.connect_timeout_ms &&
                a.request_timeout_ms == b.request_timeout_ms &&
                a.max_result_bytes == b.max_result_bytes;
        };
        for (const auto & next : candidate.mcp_providers) {
            auto current = std::find_if(options.mcp_providers.begin(), options.mcp_providers.end(),
                [&](const auto & provider) { return provider.id == next.id; });
            if (current == options.mcp_providers.end()) {
                result.providers_added.push_back(next.id);
            } else if (!provider_equal(*current, next)) {
                result.providers_replaced.push_back(next.id);
            }
        }
        for (const auto & current : options.mcp_providers) {
            auto next = std::find_if(candidate.mcp_providers.begin(), candidate.mcp_providers.end(),
                [&](const auto & provider) { return provider.id == current.id; });
            if (next == candidate.mcp_providers.end()) {
                result.providers_removed.push_back(current.id);
            }
        }
        for (const auto & next : candidate.openapi_providers) {
            auto current = std::find_if(options.openapi_providers.begin(), options.openapi_providers.end(),
                [&](const auto & provider) { return provider.id == next.id; });
            if (current == options.openapi_providers.end()) {
                result.providers_added.push_back(next.id);
            } else if (!openapi_provider_equal(*current, next)) {
                result.providers_replaced.push_back(next.id);
            }
        }
        for (const auto & current : options.openapi_providers) {
            auto next = std::find_if(candidate.openapi_providers.begin(), candidate.openapi_providers.end(),
                [&](const auto & provider) { return provider.id == current.id; });
            if (next == candidate.openapi_providers.end()) {
                result.providers_removed.push_back(current.id);
            }
        }

        if (!result.restart_required.empty()) {
            result.warning = "configuration was not applied; restart the daemon to change the listed fields";
            reload_error.clear();
            return true;
        }

        const bool providers_changed = !result.providers_added.empty() ||
            !result.providers_removed.empty() || !result.providers_replaced.empty();
        const bool native_catalog_changed = providers_changed ||
            candidate.repository_root != options.repository_root;
        if (native_catalog_changed) {
            if (*refresh_http_catalog) {
                if (!(*refresh_http_catalog)(candidate, reload_error)) {
                    result.warning = "native/MCP tool catalog change was not applied to the inbound HTTP catalog";
                    return false;
                }
            }
            if (providers_changed) {
                result.applied_fields.emplace_back("tools.providers");
            }
            if (candidate.repository_root != options.repository_root) {
                result.applied_fields.emplace_back("tools.repository_root");
            }
        }
        const bool auth_configuration_changed = !inbound_auth_configuration_equal(candidate, options);
        if (auth_configuration_changed && *refresh_http_auth) {
            if (!(*refresh_http_auth)(candidate, reload_error)) {
                result.warning = "inbound MCP authentication policy was not applied";
                return false;
            }
            result.applied_fields.emplace_back("mcp.inbound.authorization");
        }
        if (candidate.turn_timeout_ms != options.turn_timeout_ms ||
                candidate.max_turn_seconds != options.max_turn_seconds) {
            result.applied_fields.emplace_back("limits.turn_timeout_ms");
        }
        if (candidate.inference_step_timeout_ms != options.inference_step_timeout_ms) {
            result.applied_fields.emplace_back("limits.inference_step_timeout_ms");
        }
        if (candidate.tool_timeout_ms != options.tool_timeout_ms) {
            result.applied_fields.emplace_back("limits.tool_timeout_ms");
        }
        if (candidate.mcp_connect_timeout_ms != options.mcp_connect_timeout_ms) {
            result.applied_fields.emplace_back("limits.mcp_connect_timeout_ms");
        }
        if (candidate.mcp_request_timeout_ms != options.mcp_request_timeout_ms) {
            result.applied_fields.emplace_back("limits.mcp_request_timeout_ms");
        }
        if (candidate.mcp_shutdown_timeout_ms != options.mcp_shutdown_timeout_ms) {
            result.applied_fields.emplace_back("limits.mcp_shutdown_timeout_ms");
        }
        if (candidate.max_tool_rounds != options.max_tool_rounds) {
            result.applied_fields.emplace_back("limits.max_tool_rounds");
        }
        config_store->replace(std::make_shared<const daemon_options>(std::move(candidate)));
        result.config_version = config_version->fetch_add(1) + 1;
        reload_error.clear();
        return true;
    };
    agent_mcp_server_tool_registry http_registry;
    common_agent_daemon_flydelta_worker_config flydelta_worker_config;
    flydelta_worker_config.enabled = options.adaptation_flydelta_enabled;
    flydelta_worker_config.worker_count = options.adaptation_flydelta_worker_count;
    flydelta_worker_config.queue_root = options.adaptation_flydelta_queue_path;
    runtime.flydelta_job_enqueue = [queue_root = flydelta_worker_config.queue_root,
            queue_limits = flydelta_worker_config.queue_limits](
            const common_flydelta_experiment_job & job,
            std::string & enqueue_error) {
        return common_flydelta_experiment_queue_enqueue(
            queue_root, job, queue_limits, enqueue_error);
    };
    runtime.flydelta_capture_job_enqueue = [queue_root = flydelta_worker_config.queue_root,
            queue_limits = flydelta_worker_config.queue_limits,
            resource_store = runtime.resource_store.get(),
            execution_identity = runtime.flydelta_execution_identity](
            const common_flydelta_capture_candidate & candidate,
            std::string & enqueue_error) {
        enqueue_error.clear();
        if (resource_store == nullptr ||
                !common_flydelta_capture_candidate_validate(candidate, enqueue_error)) {
            if (enqueue_error.empty()) {
                enqueue_error = "FlyDelta capture candidate resource store is unavailable";
            }
            return false;
        }

        // Broad runtime discovery intentionally remains pending until a host
        // supplies typed baseline/candidate/verifier references. Persisting
        // the candidate first keeps that pending state durable without
        // manufacturing a donor job that could not resolve its fixture.
        agent_resource_put_request request;
        request.name = "flydelta-capture-candidate-" +
            hash_sha256_hex(candidate.id.data(), candidate.id.size()).substr(0, 24) + ".json";
        request.description = "Durable reference-only FlyDelta capture candidate";
        request.mime_type = "application/json";
        request.text = common_flydelta_capture_candidate_to_json(candidate);
        request.scope = common_runtime_resource_scope::session;
        request.namespace_id = candidate.scope.namespace_id;
        request.project_id = candidate.scope.project_id;
        request.session_id = candidate.scope.session_id;
        request.turn_id = candidate.scope.turn_id;
        request.source_provider = "flydelta";
        request.source_tool = "capture-candidate";
        request.created_at = std::time(nullptr);
        request.metadata.purpose = "flydelta_capture_candidate";
        request.metadata.content_summary =
            "Reference-only candidate pending host-verified donor capture.";
        request.metadata.processing_cache_key = candidate.id;
        agent_resource_descriptor descriptor;
        if (!resource_store->put_text(request, descriptor, enqueue_error) ||
                descriptor.uri.empty()) {
            if (enqueue_error.empty()) {
                enqueue_error = "FlyDelta capture candidate resource has no URI";
            }
            return false;
        }

        // The automatic source observer does not own execution semantics. A
        // donor job is therefore created only after the explicit relation
        // path has populated all three host-owned refs.
        if (candidate.baseline_ref.empty() || candidate.candidate_ref.empty() ||
                candidate.verifier_ref.empty()) return true;

        common_flydelta_experiment_job job;
        job.id = "flydelta://job/donor-capture/" +
            hash_sha256_hex(candidate.id.data(), candidate.id.size()).substr(0, 24);
        job.kind = common_flydelta_experiment_job_kind::donor_capture;
        job.seed.id = job.id;
        job.seed.behavior_key = candidate.behavior_key.empty()
            ? "flydelta/capture" : candidate.behavior_key;
        job.seed.source = candidate.source;
        job.seed.scope = candidate.scope;
        job.seed.split = common_flydelta_training_split::train;
        job.seed.task_fingerprint = candidate.task_fingerprint.empty()
            ? candidate.transaction_id : candidate.task_fingerprint;
        job.seed.model_profile_fingerprint = candidate.model_profile_fingerprint;
        if (!execution_identity || candidate.model_profile_fingerprint != execution_identity->model_profile_fingerprint) {
            enqueue_error = "FlyDelta donor candidate model fingerprint does not match the resident execution profile";
            return false;
        }
        job.seed.tokenizer_fingerprint = execution_identity->tokenizer_fingerprint;
        job.seed.template_fingerprint = execution_identity->template_fingerprint;
        job.seed.execution_context_fingerprint = execution_identity->execution_context_fingerprint;
        job.seed.baseline_ref = candidate.baseline_ref;
        job.seed.candidate_ref = candidate.candidate_ref;
        job.seed.verifier_ref = candidate.verifier_ref;
        job.seed.evidence_ref = candidate.evidence_refs.front();
        job.seed.transaction_ids = {candidate.transaction_id};
        job.capture_candidate_ids = {descriptor.uri};
        job.code_revision = "flydelta-donor-capture-v1";
        if (!common_flydelta_experiment_job_validate(job, 128, enqueue_error)) return false;
        return common_flydelta_experiment_queue_enqueue(
            queue_root, job, queue_limits, enqueue_error);
    };
    // Reuse is deliberately a normal bounded concept-synthesis job, not a
    // second evaluator or a direct runtime activation.  The shared material
    // runtime has already made the relation family durable; only a family
    // with compatible, completed trajectories may bypass fresh capture.
    // Otherwise the ordinary relation -> capture -> synthesis path remains
    // the sole fallback.
    if (!runtime.flydelta_reuse_first_observer &&
            runtime.flydelta_teaching_material_runtime &&
            runtime.flydelta_teaching_material_observer) {
        runtime.flydelta_reuse_first_observer = [
                material_runtime = runtime.flydelta_teaching_material_runtime,
                candidate_index = runtime.flydelta_concept_candidate_index,
                relation_observer = runtime.flydelta_teaching_material_observer,
                queue_root = flydelta_worker_config.queue_root,
                queue_limits = flydelta_worker_config.queue_limits](
                const common_flydelta_teaching_relation & relation,
                const common_learning_transaction & transaction,
                bool & reused,
                std::string & reuse_error) {
            reuse_error.clear();
            reused = false;
            if (relation.status != common_flydelta_teaching_relation_status::resolved ||
                    !relation.host_approved || relation.control_ref.empty()) return true;

            // The candidate index is the project-scoped, reference-only
            // reuse gate.  Material readiness alone is insufficient because
            // it cannot distinguish an accidental compatible group from a
            // prior, durable session candidate family.
            if (!candidate_index) return true;
            common_agent_concept_candidate_family_query family_query;
            family_query.concept_key = relation.teaching_key;
            family_query.namespace_id = relation.scope.namespace_id;
            family_query.project_id = relation.scope.project_id;
            family_query.behavior_key = relation.behavior_key;
            family_query.applicability_scope_fingerprint =
                relation.applicability_scope_fingerprint;
            family_query.model_profile_fingerprint = relation.model_profile_fingerprint;
            family_query.tokenizer_fingerprint = relation.tokenizer_fingerprint;
            family_query.template_fingerprint = relation.template_fingerprint;
            family_query.capture_layout_revision = relation.capture_layout_revision;
            family_query.oracle_revision = relation.oracle_revision.empty()
                ? relation.verifier_ref : relation.oracle_revision;
            common_agent_concept_candidate_family candidate_family;
            if (!candidate_index->find_project_reusable_family(
                    family_query, candidate_family, reuse_error)) return false;
            if (candidate_family.members.empty()) return true;

            common_flydelta_teaching_material_group group;
            bool family_available = false;
            if (!material_runtime->resolve_group_for_family(
                    relation.teaching_key, relation.behavior_key,
                    group, family_available, reuse_error, common_flydelta_teaching_material_mode::automatic, &relation.scope)) return false;
            if (!family_available) return true;
            common_flydelta_teaching_material_group ready_group;
            if (!material_runtime->resolve_ready_group(
                    group.group_ref, ready_group, reuse_error)) return false;
            if (!ready_group.trajectory_material_ready) return true;

            // Only the reuse path persists early.  On a miss the generic
            // assembly performs the usual single observe/capture flow, so
            // an unavailable family never causes duplicate durable writes.
            // A hit combines this newly verified relation with prior,
            // compatible trajectories through the existing material store.
            if (!relation_observer(relation, reuse_error)) return false;

            common_flydelta_experiment_job job;
            const std::string identity = relation.id + "\n" + group.group_ref + "\n" +
                transaction.id;
            job.id = "flydelta://job/reuse-concept-synthesis/" +
                hash_sha256_hex(identity.data(), identity.size()).substr(0, 32);
            job.kind = common_flydelta_experiment_job_kind::concept_synthesis;
            job.seed.id = job.id;
            job.seed.teaching_key = relation.teaching_key;
            job.seed.behavior_key = relation.behavior_key;
            job.seed.source = relation.source;
            job.seed.scope = relation.scope;
            job.seed.split = common_flydelta_training_split::train;
            job.seed.task_fingerprint = relation.task_fingerprint;
            job.seed.model_profile_fingerprint = relation.model_profile_fingerprint;
            job.seed.tokenizer_fingerprint = relation.tokenizer_fingerprint;
            job.seed.template_fingerprint = relation.template_fingerprint;
            if (!common_flydelta_teaching_material_execution_matches(material_runtime->identity(),
                    relation.model_profile_fingerprint, relation.tokenizer_fingerprint,
                    relation.template_fingerprint, material_runtime->identity().execution_context_fingerprint,
                    relation.capture_layout_revision, reuse_error)) return false;
            job.seed.execution_context_fingerprint = material_runtime->identity().execution_context_fingerprint;
            job.seed.baseline_ref = relation.baseline_ref;
            job.seed.candidate_ref = relation.conditioned_ref;
            job.seed.verifier_ref = relation.verifier_ref;
            job.seed.evidence_ref = relation.evidence_ref;
            job.seed.transaction_ids = {transaction.id};
            job.teaching_material_group_ref = group.group_ref;
            job.code_revision = "flydelta-project-reuse-v1";
            if (!common_flydelta_experiment_job_validate(job, 128, reuse_error)) return false;
            bool already_queued = false;
            if (!common_flydelta_experiment_queue_contains(
                    queue_root, job.id, already_queued, reuse_error)) return false;
            if (!already_queued && !common_flydelta_experiment_queue_enqueue(
                    queue_root, job, queue_limits, reuse_error)) return false;
            reused = true;
            return true;
        };
    }
    if (!runtime.flydelta_model_adapter && runtime.flydelta_model_host) {
        std::string adapter_error;
        runtime.flydelta_model_adapter = common_flydelta_model_adapter_from_host(
            *runtime.flydelta_model_host, adapter_error);
        if (!runtime.flydelta_model_adapter) {
            std::fprintf(stderr, "FlyDelta model host registration failed: %s\n",
                adapter_error.c_str());
        }
    }
    if (!runtime.flydelta_model_adapter && runtime.flydelta_evaluator_config &&
            runtime.flydelta_evaluator_callbacks) {
        std::string adapter_error;
        runtime.flydelta_model_adapter = common_flydelta_model_adapter_from_evaluator(
            *runtime.flydelta_evaluator_config,
            *runtime.flydelta_evaluator_callbacks,
            runtime.flydelta_model_capabilities,
            adapter_error);
        if (!runtime.flydelta_model_adapter) {
            std::fprintf(stderr, "FlyDelta model adapter registration failed: %s\n",
                adapter_error.c_str());
        }
    }
    if (runtime.flydelta_model_adapter) {
        // Observability follows the actual registered adapter. This is not a
        // search or promotion decision; the worker still receives the adapter
        // as its bounded-slice execution seam below.
        runtime.flydelta_model_capabilities =
            runtime.flydelta_model_adapter->capabilities;
    }
    flydelta_worker_config.model_adapter = runtime.flydelta_model_adapter;
    const auto canary_admission_mutex = std::make_shared<std::mutex>();
    flydelta_worker_config.persist_completed_report =
        [lifecycle_store = runtime.flydelta_review_lifecycle_store,
            registry = runtime.flydelta_sideband_registry,
            review_store = runtime.flydelta_sideband_review_store,
            material_runtime = runtime.flydelta_teaching_material_runtime,
            policy = options.adaptation_flydelta_canary_policy,
            canary_admission_mutex](
            const common_flydelta_experiment_job & job,
            const common_flydelta_experiment_worker_report & report,
            std::string & persist_error) {
            persist_error.clear();
            if (!lifecycle_store) return true;

            if (!report.trace_json.empty()) {
                common_flydelta_lifecycle_event_context trace_context;
                trace_context.event_id = job.id + ":trace";
                trace_context.idempotency_key = trace_context.event_id;
                trace_context.source_id = "daemon-flydelta-worker";
                trace_context.scope = job.seed.scope;
                trace_context.content_hash = job.id + ":trace";
                trace_context.created_at = job.id;
                if (!common_flydelta_append_worker_trace_lifecycle(
                        *lifecycle_store, trace_context, job.id,
                        report.trace_json, persist_error)) return false;
            }

            if (report.has_evaluation_report) {
                common_flydelta_lifecycle_event_context context;
                context.event_id = job.id + ":evaluation";
                context.idempotency_key = context.event_id;
                context.source_id = "daemon-flydelta-worker";
                context.scope = job.seed.scope;
                context.content_hash = report.evaluation_report.revision_id + ":" +
                    report.evaluation_report.candidate_id;
                context.created_at = job.id;
                if (!common_flydelta_append_evaluation_lifecycle(
                        *lifecycle_store, context, report.evaluation_report,
                        report.evaluation_fixture_results, persist_error)) return false;

                if (!report.counterfactual_reports.empty()) {
                    common_flydelta_promotion_policy policy;
                    common_flydelta_promotion_summary summary;
                    const std::string summary_id = job.id + ":promotion-summary";
                    if (!common_flydelta_promotion_summary_from_reports(
                            summary_id, report.counterfactual_reports, policy,
                            summary, persist_error)) return false;
                    common_flydelta_lifecycle_event_context summary_context;
                    summary_context.event_id = summary_id;
                    summary_context.idempotency_key = summary_id;
                    summary_context.source_id = "daemon-flydelta-worker";
                    summary_context.scope = job.seed.scope;
                    summary_context.content_hash = summary.candidate_id + ":" + summary.id;
                    summary_context.created_at = job.id;
                    if (!common_flydelta_append_promotion_summary_lifecycle(
                            *lifecycle_store, summary_context, summary, persist_error)) return false;
                }
            }

            for (const auto & counterfactual : report.counterfactual_reports) {
                common_flydelta_lifecycle_event_context context;
                context.event_id = job.id + ":counterfactual:" +
                    counterfactual.experiment_id + ":" + counterfactual.fixture_id;
                context.idempotency_key = context.event_id;
                context.source_id = "daemon-flydelta-worker";
                context.scope = job.seed.scope;
                context.content_hash = counterfactual.experiment_id;
                context.created_at = job.id;
                if (!common_flydelta_append_counterfactual_lifecycle(
                        *lifecycle_store, context, counterfactual, persist_error)) {
                    return false;
                }
            }

            // Admission consumes the report only after every report record
            // above is durable.  It uses the existing registry/review journal
            // and refuses to invent an artifact, binding, contrast or
            // baseline identity when the completed worker job lacks one.
            if (!registry || !review_store ||
                    policy.mode != common_flydelta_canary_mode::policy ||
                    !policy.allow_auto_admission ||
                    job.teaching_material_group_ref.empty()) {
                return true;
            }
            common_flydelta_teaching_material_group material_group;
            if (!material_runtime || !material_runtime->resolve_ready_group(
                    job.teaching_material_group_ref, material_group, persist_error)) {
                if (persist_error.empty()) {
                    // A not-ready group is a normal non-admission outcome;
                    // it must not turn a completed worker report into a
                    // persistence failure.
                    persist_error.clear();
                    return true;
                }
                return false;
            }
            if (!material_group.trajectory_material_ready) return true;

            std::lock_guard<std::mutex> admission_lock(*canary_admission_mutex);
            const auto manifests = registry->list();
            for (const auto & counterfactual : report.counterfactual_reports) {
                const auto manifest_it = manifests.find(counterfactual.candidate_id);
                if (manifest_it == manifests.end() ||
                        manifest_it->second.status != common_flydelta_sideband_status::candidate ||
                        manifest_it->second.binding_key.empty() ||
                        counterfactual.baseline_deployment_fingerprint.empty()) {
                    continue;
                }
                common_flydelta_activation_binding binding;
                std::string admission_error;
                if (!registry->binding(manifest_it->second.binding_key, binding, admission_error) ||
                        binding.selected_revision_id.empty()) {
                    continue;
                }
                common_flydelta_auto_canary_request request;
                request.source_manifest = manifest_it->second;
                request.binding_key = manifest_it->second.binding_key;
                request.baseline_deployment_fingerprint =
                    counterfactual.baseline_deployment_fingerprint;
                request.rollback_revision_id = binding.selected_revision_id;
                request.event_id = job.id + ":auto-canary:" + counterfactual.candidate_id;
                request.oracle_revision = manifest_it->second.oracle_revision;
                request.scope_fingerprint = manifest_it->second.applicability.scope_fingerprint;
                request.source_candidate_refs = {counterfactual.candidate_id};
                if (!job.seed.scope.session_id.empty()) {
                    request.supporting_session_ids = {job.seed.scope.session_id};
                }
                if (!job.seed.task_fingerprint.empty()) {
                    request.task_fingerprints = {job.seed.task_fingerprint};
                }
                request.synthesis_strategy = manifest_it->second.generalization.synthesis_strategy;
                request.admission.resolved_host_relation = true;
                // A ready group is only produced by the existing host-owned
                // contrast/capture path; source jobs without it cannot be
                // auto-admitted.  The evaluator outcome remains the actual
                // semantic signal.
                request.admission.has_contrast_and_control = true;
                request.admission.source_is_research_or_reflection =
                    job.seed.source == common_adaptation_evidence_source::research_alternative ||
                    job.seed.source == common_adaptation_evidence_source::reflection_alternative;
                request.admission.profile_binding_available = true;
                request.admission.compatible_arm = true;
                request.admission.regressed_dimensions =
                    counterfactual.semantic_progress.outcome ==
                        common_flydelta_semantic_progress_outcome::regressed ||
                    !counterfactual.semantic_progress.regressed_dimensions.empty();
                request.admission.host_counterfactual_helped =
                    counterfactual.outcome == common_flydelta_counterfactual_outcome::helped;
                request.admission.progress = counterfactual.semantic_progress;

                common_flydelta_sideband_manifest generalized;
                common_flydelta_sideband_review staged;
                if (!common_flydelta_auto_admit_progress_only_canary(
                        *registry, *review_store, policy, request, generalized,
                        staged, admission_error)) {
                    // Rejection is an expected policy result.  A genuine
                    // journal/registry conflict remains actionable.
                    if (admission_error.rfind("FlyDelta automatic canary admission rejected:", 0) == 0) {
                        continue;
                    }
                    persist_error = std::move(admission_error);
                    return false;
                }
            }
            return true;
        };
    flydelta_worker_config.schedule_next_action =
        [queue_root = flydelta_worker_config.queue_root,
            queue_limits = flydelta_worker_config.queue_limits](
            const common_flydelta_experiment_job & parent_job,
            const common_flydelta_experiment_worker_report & report,
            std::string & schedule_error) {
            std::vector<std::string> graft_refs = report.graft_direction_refs;
            if (graft_refs.empty() && !report.graft_direction_ref.empty()) {
                graft_refs.push_back(report.graft_direction_ref);
            }
            if (graft_refs.empty()) graft_refs.push_back({});
            for (const auto & graft_ref : graft_refs) {
                common_flydelta_experiment_collection_result collection_result;
                if (!common_flydelta_collect_next_action_job(
                        queue_root, queue_limits, parent_job, report.next_action,
                        report.bootstrap_zoom_state_ref, report.search_state_ref,
                        report.representation_augmentation_state_ref,
                        graft_ref, collection_result, schedule_error)) {
                    return false;
                }
            }
            return true;
        };
    flydelta_worker_config.bind_teaching_material_group =
        [material_runtime = runtime.flydelta_teaching_material_runtime](
            common_flydelta_experiment_job & parent_job,
            std::string & binding_error) {
            binding_error.clear();
            if (parent_job.kind != common_flydelta_experiment_job_kind::search_pipeline ||
                    !parent_job.teaching_material_group_ref.empty() ||
                    !material_runtime) return true;
            common_flydelta_teaching_material_group group;
            bool available = false;
            const bool resolved = parent_job.seed.teaching_key.empty()
                ? material_runtime->resolve_group_for_behavior(
                    parent_job.seed.behavior_key, group, available, binding_error,
                    common_flydelta_teaching_material_mode::automatic, &parent_job.seed.scope)
                : material_runtime->resolve_group_for_family(
                    parent_job.seed.teaching_key, parent_job.seed.behavior_key,
                    group, available, binding_error, common_flydelta_teaching_material_mode::automatic, &parent_job.seed.scope);
            if (!resolved) return false;
            if (available) parent_job.teaching_material_group_ref = group.group_ref;
            return true;
        };
    const auto persist_effects = flydelta_worker_config.persist_completed_report;
    const auto bind_parent = flydelta_worker_config.bind_teaching_material_group;
    const auto schedule_effects = flydelta_worker_config.schedule_next_action;
    const auto lifecycle_store = runtime.flydelta_review_lifecycle_store;
    flydelta_worker_config.persist_completed_report =
        [persist_effects, bind_parent, lifecycle_store](const auto & job, const auto & report, std::string & commit_error) {
            if (!lifecycle_store) { commit_error = "FlyDelta durable worker commits require a lifecycle store"; return false; }
            common_flydelta_experiment_job parent;
            std::string lookup_error;
            if (!common_flydelta_resolve_worker_commit_parent(*lifecycle_store, job, parent, lookup_error)) {
                bool existing = false;
                const auto key = "flydelta://worker-commit/" + hash_sha256_hex(job.id.data(), job.id.size());
                if (!lifecycle_store->contains_idempotency(key, existing, commit_error)) return false;
                if (existing) { commit_error = lookup_error; return false; }
                parent = job;
                if (!(report.has_experiment_plan && report.experiment_plan.search_anchor_pending) &&
                        bind_parent && !bind_parent(parent, commit_error)) return false;
            }
            return common_flydelta_append_worker_commit_intent(*lifecycle_store, job, report, commit_error, &parent) &&
                (!persist_effects || persist_effects(job, report, commit_error));
        };
    flydelta_worker_config.schedule_next_action =
        [schedule_effects, lifecycle_store](const auto & job, const auto & report, std::string & schedule_error) {
            common_flydelta_experiment_job parent;
            return lifecycle_store && common_flydelta_resolve_worker_commit_parent(
                *lifecycle_store, job, parent, schedule_error) &&
                (!schedule_effects || schedule_effects(parent, report, schedule_error));
        };
    flydelta_worker_config.acknowledge_completed_report =
        [lifecycle_store](const auto & job, std::string & ack_error) {
            if (!lifecycle_store) { ack_error = "FlyDelta worker acknowledgement requires a lifecycle store"; return false; }
            return common_flydelta_acknowledge_worker_commit(*lifecycle_store, job, ack_error);
        };
    // The binding has been frozen before commit; never resolve it again
    // between durable intent and enqueue (including after a restart).
    flydelta_worker_config.bind_teaching_material_group = {};
    flydelta_worker_config.recover_continuations =
        [lifecycle_store, queue_root = flydelta_worker_config.queue_root,
         queue_limits = flydelta_worker_config.queue_limits,
         persist_effects, schedule = flydelta_worker_config.schedule_next_action](std::string & recovery_error) {
            recovery_error.clear();
            if (!lifecycle_store) { recovery_error = "FlyDelta recovery requires a lifecycle store"; return false; }
            return common_flydelta_recover_worker_commits(*lifecycle_store, queue_root, queue_limits,
                    persist_effects, schedule, recovery_error) &&
                common_flydelta_recover_anchor_continuations(*lifecycle_store, queue_root, queue_limits, recovery_error);
        };
    std::optional<common_agent_daemon_dispatcher> dispatcher_holder;
    try {
        dispatcher_holder.emplace(std::move(runtime), options.queue_capacity, options.worker_count,
            std::move(flydelta_worker_config));
    } catch (const std::exception & exception) {
        std::fprintf(stderr, "failed to start daemon dispatcher: %s\n", exception.what());
        return 2;
    }
    auto & dispatcher = *dispatcher_holder;
    if (options.http_enabled && !build_http_tool_catalog(options, http_registry, error)) {
        std::fprintf(stderr, "failed to resolve daemon MCP HTTP tool catalog: %s\n", error.c_str());
        return 2;
    }
    std::unique_ptr<agent_mcp_http_server> http_server;
    std::thread http_thread;
    std::shared_ptr<const agent_mcp_authenticator> inbound_authenticator;
    if (options.http_enabled || options.tcp_enabled) {
        if (!build_inbound_mcp_authenticator(options, inbound_authenticator, error)) {
            std::fprintf(stderr, "failed to configure inbound authentication: %s\n", error.c_str());
            return 2;
        }
    }
    if (options.tcp_enabled && !inbound_authenticator) {
        std::fprintf(stderr, "TCP mode requires configured inbound authentication\n");
        return 2;
    }
    if (options.http_enabled) {
        agent_mcp_http_server_options http_options;
        http_options.listen_address = options.http_listen_address;
        http_options.port = options.http_port;
        http_options.path = options.http_path;
        http_options.allowed_origin = options.http_allowed_origin;
        http_options.bearer_token = options.http_bearer_token;
        http_options.authenticator = inbound_authenticator;
        http_options.max_body_bytes = options.http_max_body_bytes;
        http_options.max_result_bytes = options.http_max_result_bytes;
        http_options.server_name = "llama-agent-daemon-mcp";
        const auto skills = [config_store, catalog_memory_store, catalog_plan_store, catalog_resource_store,
                verified = runtime.template_libraries](const agent_mcp_request_context & context,
                const std::string & method, const agent_mcp_json & params, agent_mcp_json & result, std::string & callback_error) {
            const auto active = config_store->snapshot();
            auto libraries = active->bootstrap_libraries;
            if (!active->bootstrap_package.empty()) libraries.push_back({"bootstrap.default", active->bootstrap_package, "host", {}, {}});
            if (active->investigation.enabled && !active->investigation.workflow_package.empty())
                libraries.push_back({"investigation.default", active->investigation.workflow_package, "host", {}, {}});
            agent_mcp_skill_catalog catalog;
            return agent_mcp_load_library_skills(libraries, *catalog_memory_store, *catalog_plan_store,
                *catalog_resource_store, context.caller, verified.get(), catalog, callback_error) &&
                agent_mcp_read_skill_method(catalog, method, params, result, callback_error);
        };
        http_options.skills = skills;
        http_options.list_resources = [skills](const agent_mcp_request_context & context, const agent_mcp_json & params,
                agent_mcp_json & result, std::string & callback_error) {
            result = agent_mcp_first_party_app_resources();
            agent_mcp_json methods;
            if (!skills(context, "resources/list", params, methods, callback_error)) return false;
            for (const auto & method : methods["resources"]) result["resources"].push_back(method);
            return true;
        };
        http_options.read_resource = [skills](const agent_mcp_request_context & context, const agent_mcp_json & params,
                agent_mcp_json & result, std::string & callback_error) {
            const std::string uri = params.value("uri", "");
            if (uri.empty()) { callback_error = "resources/read requires a uri"; return false; }
            if (uri.rfind("skill://", 0) == 0) return skills(context, "resources/read", params, result, callback_error);
            return agent_mcp_read_first_party_app_resource(uri, result, callback_error);
        };
        http_options.agent_tools_enabled = options.http_agent_tools_enabled;
        http_options.tasks_enabled = options.http_agent_tools_enabled;
        if (http_options.tasks_enabled) {
            http_options.protocol_version = "2025-11-25";
        }
        http_options.max_delegation_depth = options.http_max_delegation_depth;
        http_options.default_policy = {
            "daemon-http",
            "llama-agent",
            "local",
            "",
            options.tool_profile,
            {},
            configured_profile_allows_policy_gated_writes(options),
        };
        http_options.execute_tool = [&dispatcher](
                const agent_mcp_caller_policy & policy,
                const std::string & tool_name,
                const agent_mcp_json & arguments,
                agent_mcp_server_tool_result & result,
                std::string & callback_error) {
            common_agent_daemon_command command;
            command.request_id = "mcp-http-tool";
            command.type = common_agent_daemon_command_type::execute_tool;
            command.tool = common_agent_daemon_tool_payload{
                {policy.namespace_id, policy.caller_id + "-session"},
                policy.project_id,
                policy.tool_profile,
                tool_name,
                arguments.dump(),
                policy.allow_writes,
            };
            common_agent_daemon_command_result daemon_result;
            if (!dispatcher.execute(command, daemon_result, callback_error)) {
                const auto & tool_result = daemon_result.tool_result;
                agent_mcp_set_tool_call_result(
                    result,
                    false,
                    agent_mcp_json::parse(tool_result.content_json, nullptr, false),
                    tool_result.safe_summary.empty()
                        ? "The tool execution failed." : tool_result.safe_summary,
                    tool_result.failure_code.empty()
                        ? "tool.execution_failed" : tool_result.failure_code,
                    common_tool_failure_class_name(tool_result.failure_class),
                    tool_result.retryable,
                    tool_result.raw_diagnostic.empty() ? callback_error : tool_result.raw_diagnostic);
                return false;
            }
            const auto & tool_result = daemon_result.tool_result;
            agent_mcp_set_tool_call_result(
                result,
                tool_result.ok,
                agent_mcp_json::parse(tool_result.content_json, nullptr, false),
                tool_result.content_summary,
                tool_result.failure_code,
                common_tool_failure_class_name(tool_result.failure_class),
                tool_result.retryable,
                tool_result.raw_diagnostic);
            callback_error = daemon_result.error;
            return result.ok;
        };
        http_options.execute_agent_tool = [&dispatcher, &options](
                const agent_mcp_caller_policy & policy,
                const std::string & operation,
                const agent_mcp_json & arguments,
                agent_mcp_server_tool_result & result,
                std::string & callback_error) {
            const std::string input = arguments.value("task", arguments.value("text", std::string()));
            if (input.empty()) {
                callback_error = "agent delegation requires a non-empty task or text";
                return false;
            }

            static std::atomic<uint64_t> next_inbound_id = 1;
            const uint64_t inbound_id = next_inbound_id.fetch_add(1);
            common_agent_inbound_request inbound;
            inbound.request_id = policy.caller_id + "-delegation-" + std::to_string(inbound_id);
            inbound.caller_id = policy.caller_id;
            inbound.task = input;
            inbound.namespace_id = policy.namespace_id;
            inbound.project_id = policy.project_id;
            inbound.session_id = policy.caller_id + "-delegated";
            inbound.turn_id = "delegated-" + std::to_string(inbound_id);
            inbound.delegation_depth = arguments.value("delegation_depth", 0);

            const std::string thinking_mode = arguments.value("thinking_mode", "reflective");
            if (!parse_common_agent_thinking_request(thinking_mode, inbound.thinking_request)) {
                callback_error = "unsupported inbound thinking_mode: " + thinking_mode;
                return false;
            }
            if (!read_optional_inbound_limit(
                    arguments, "max_reflection_rounds", inbound.limits.max_reflection_rounds, callback_error) ||
                    !read_optional_inbound_limit(
                    arguments, "max_plan_revisions", inbound.limits.max_plan_revisions, callback_error)) {
                return false;
            }
            if (arguments.contains("max_research_iterations")) {
                if (!arguments["max_research_iterations"].is_number_integer() ||
                        arguments["max_research_iterations"].get<int>() < 0) {
                    callback_error = "max_research_iterations must be a non-negative integer";
                    return false;
                }
                inbound.limits.max_research_iterations =
                    static_cast<size_t>(arguments["max_research_iterations"].get<int>());
            }
            if (arguments.contains("max_tool_rounds")) {
                if (!arguments["max_tool_rounds"].is_number_integer() ||
                        arguments["max_tool_rounds"].get<int>() < 0) {
                    callback_error = "max_tool_rounds must be a non-negative integer";
                    return false;
                }
                inbound.limits.max_tool_rounds =
                    static_cast<size_t>(arguments["max_tool_rounds"].get<int>());
            }
            if (arguments.contains("resource_refs")) {
                if (!arguments["resource_refs"].is_array()) {
                    callback_error = "resource_refs must be an array";
                    return false;
                }
                for (const auto & value : arguments["resource_refs"]) {
                    if (!value.is_string() || value.get<std::string>().empty()) {
                        callback_error = "resource_refs must contain non-empty strings";
                        return false;
                    }
                    common_agent_input_resource input_resource;
                    input_resource.resource.uri = value.get<std::string>();
                    input_resource.role = "reference";
                    inbound.input_resources.push_back(std::move(input_resource));
                }
            }

            common_agent_deliberation_policy inbound_policy;
            if (!resolve_inbound_deliberation_policy(inbound, options, inbound_policy, callback_error)) {
                return false;
            }

            common_agent_daemon_command command;
            command.request_id = inbound.request_id;
            command.type = common_agent_daemon_command_type::run_turn;
            command.turn = common_agent_daemon_turn_payload{};
            // Agent-to-agent callers need a compact handoff summary by default.
            // This remains scoped to the delegated turn; ordinary client turns
            // still opt in through their own include_summary field.
            command.turn->include_summary = true;
            command.turn->request.request_id = command.request_id;
            command.turn->request.turn.mode = common_agent_runtime_host_mode::agent;
            command.turn->request.turn.prompt = operation == "summarize"
                ? "Summarize the following text concisely:\n\n" + input
                : operation == "review_plan"
                    ? "Review the following plan for risks, omissions, and next steps:\n\n" + input
                    : input;
            command.turn->request.turn.session_id = inbound.session_id;
            command.turn->request.turn.namespace_id = inbound.namespace_id;
            command.turn->request.turn.project_id = inbound.project_id;
            command.turn->request.turn.turn_id = inbound.turn_id;
            command.turn->request.turn.deliberation_policy_override = inbound_policy;
            command.turn->request.turn.input_resources = std::move(inbound.input_resources);
            command.turn->request.turn.allow_policy_gated_writes = policy.allow_writes;
            if (!policy.allowed_tools.empty()) {
                command.turn->request.turn.allowed_exposed_tool_names = policy.allowed_tools;
            }
            command.turn->request.turn.n_predict = static_cast<int>(options.n_predict);
            command.turn->request.turn.execution_control = make_common_agent_runtime_execution_control({
                options.turn_timeout_ms,
                options.inference_step_timeout_ms,
                options.tool_timeout_ms,
                options.mcp_connect_timeout_ms,
                options.mcp_request_timeout_ms,
                options.mcp_shutdown_timeout_ms,
            });
            common_agent_daemon_command_result command_result;
            if (!dispatcher.execute(command, command_result, callback_error) && !command_result.turn_result.unverified_draft &&
                    !(command_result.turn_result.review_progress &&
                      !command_result.turn_result.review_progress->blocked_reason.empty())) {
                return false;
            }
            result.ok = command_result.turn_result.ok;
            result.structured_content = {
                {"operation", operation},
                {"request_id", command.request_id},
                {"operation_id", command.request_id},
                {"thinking_mode", common_agent_thinking_mode_name(inbound_policy.mode)},
                {"response", command_result.turn_result.response},
                {"plan_id", command_result.turn_result.plan_id},
                {"event_count", command_result.turn_result.event_count},
                {"trace_count", command_result.turn_result.trace_count},
            };
            if(command_result.turn_result.review_progress)
                result.structured_content["review_progress"]=common_agent_review_progress_json(*command_result.turn_result.review_progress);
            if(command_result.turn_result.unverified_draft)
                result.structured_content["unverified_draft"]=common_agent_unverified_draft_json(*command_result.turn_result.unverified_draft);
            if (command_result.turn_summary.has_value()) {
                const auto & summary = *command_result.turn_summary;
                result.structured_content["turn_summary"] = {
                    {"mode", summary.mode},
                    {"status", summary.status},
                    {"objective", summary.objective},
                    {"phases", summary.phases},
                    {"tools_used", summary.tools_used},
                    {"plan_revisions", summary.plan_revisions},
                    {"sources", summary.sources},
                    {"evidence_items", summary.evidence_items},
                    {"unresolved_items", summary.unresolved_items},
                    {"verified", summary.verified},
                    {"stop_reason", summary.stop_reason},
                    {"unresolved", summary.unresolved},
                };
            }
            result.content = {{{"type", "text"}, {"text", command_result.turn_result.response}}};
            result.safe_summary = command_result.turn_result.response;
            if (!result.ok) {
                result.failure_code = "agent.delegation_failed";
                result.failure_class = command_result.turn_result.failure_class == common_agent_failure_class::timeout
                    ? "timeout" : "execution";
                callback_error = command_result.turn_result.error;
            }
            return result.ok;
        };
        http_options.subscribe_events = [&dispatcher](common_agent_event_stream_subscription subscription) {
            return dispatcher.subscribe_events(std::move(subscription));
        };
        http_options.unsubscribe_events = [&dispatcher](const std::string & subscription_id) {
            dispatcher.unsubscribe_events(subscription_id);
        };
        http_options.wait_for_event = [&dispatcher](
                const std::string & subscription_id,
                common_agent_event_stream_delivery & delivery,
                std::chrono::milliseconds timeout) {
            return dispatcher.wait_for_event(subscription_id, delivery, timeout);
        };
        http_server = std::make_unique<agent_mcp_http_server>(std::move(http_registry), std::move(http_options));
        *refresh_http_catalog = [&dispatcher, &http_server, &build_http_tool_catalog](
            const daemon_options & current_options,
            std::string & refresh_error) {
            agent_mcp_server_tool_registry next_registry;
            if (!build_http_tool_catalog(current_options, next_registry, refresh_error)) {
                return false;
            }
            if (!http_server->replace_registry(std::move(next_registry), refresh_error)) {
                return false;
            }
            http_server->replace_default_policy({
                "daemon-http",
                "llama-agent",
                "local",
                "",
                current_options.tool_profile,
                {},
                configured_profile_allows_policy_gated_writes(current_options),
            });
            refresh_error.clear();
            return true;
        };
        *refresh_http_auth = [&http_server](
                const daemon_options & current_options,
                std::string & refresh_error) {
            std::shared_ptr<const agent_mcp_authenticator> next_authenticator;
            if (!build_inbound_mcp_authenticator(current_options, next_authenticator, refresh_error)) {
                return false;
            }
            http_server->replace_authenticator(std::move(next_authenticator));
            refresh_error.clear();
            return true;
        };
        if (!http_server->bind(error)) {
            std::fprintf(stderr, "failed to bind daemon MCP HTTP server: %s\n", error.c_str());
            return 2;
        }
        http_thread = std::thread([&http_server, &error]() {
            http_server->listen(error);
        });
    }

    const bool jsonl_ok = options.unix_socket_enabled
        ? run_agent_daemon_unix_socket_adapter(options, config_store, dispatcher, inbound_authenticator, error)
        : options.tcp_enabled
            ? run_agent_daemon_tcp_adapter(options, config_store, dispatcher, inbound_authenticator, error)
            : run_agent_daemon_jsonl_adapter(stdin, stdout, options, config_store, dispatcher, error);
    if (http_server) {
        http_server->stop();
        if (http_thread.joinable()) http_thread.join();
    }
    if (!jsonl_ok) {
        if (!error.empty()) {
            std::fprintf(stderr, "daemon adapter failed: %s\n", error.c_str());
        }
        return 2;
    }

    return 0;
}
