#include "agent-server-context-host.h"
#include "agent-alc-adapter.h"
#include "../../../src/llama-model.h"

#include "../cli/agent-cli-inference.h"
#include "agent/adaptation/flydelta/flydelta-activation.h"
#include "agent/adaptation/flydelta/flydelta-evaluator.h"
#include "agent/adaptation/flydelta/flydelta-recirculation-memory.h"

#include "log.h"
#include "common.h"
#include "server-context.h"
#include "ggml-backend.h"
#include "hash/hash.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <utility>

namespace {

bool server_context_host_trace_enabled() {
    const char * value = std::getenv("LLAMA_AGENT_RESIDENT_TRACE");
    return value != nullptr && value[0] != '\0' && value[0] != '0';
}

void server_context_host_trace(const char * event, const common_agent_server_context_host_config * config = nullptr) {
    if (!server_context_host_trace_enabled()) {
        return;
    }
    std::fprintf(stderr, "agent server_context host trace: event=%s", event);
    if (config != nullptr) {
        std::fprintf(stderr,
            " model=%s n_ctx=%d n_threads=%d n_parallel=%d n_sequences=%d"
            " requested_gpu_layers=%d fit_params=%s reserve_flydelta_workspace=%s",
            config->context_key.load_key.model.c_str(),
            config->context_key.n_ctx,
            config->context_key.n_threads,
            config->context_key.n_parallel,
            config->context_key.n_sequences,
            config->context_key.load_key.n_gpu_layers,
            config->context_key.load_key.fit_params ? "true" : "false",
            config->context_key.load_key.reserve_flydelta_workspace ? "true" : "false");
    }
    std::fprintf(stderr, "\n");
    std::fflush(stderr);
}

void initialize_server_context_host_once() {
    static std::once_flag once;
    std::call_once(once, []() {
        common_init();
        llama_backend_init();
        llama_numa_init(GGML_NUMA_STRATEGY_DISABLED);
    });
}

} // namespace

common_agent_server_context_load_key make_agent_server_context_load_key(
        const common_agent_inference_options & options) {
    return {
        options.model,
        options.n_gpu_layers,
        options.fit_params,
        options.mmproj,
        options.reserve_flydelta_workspace,
    };
}

common_agent_server_context_context_key make_agent_server_context_context_key(
        const common_agent_inference_options & options) {
    return {
        make_agent_server_context_load_key(options),
        std::max(1, options.n_parallel),
        std::max(1, options.n_sequences),
        static_cast<int>(options.context_size_tokens),
        options.n_threads,
    };
}

common_agent_server_context_host_config make_agent_server_context_host_config(
        const common_agent_inference_options & options) {
    return {
        make_agent_server_context_context_key(options),
        LOG_LEVEL_WARN,
        options.per_sequence_cvec_batch,
        options.per_sequence_factorized_cvec_batch,
        options.teacher_scoring_backend,
        options.agent_trace,
        options.experimental_recirculation_auto_reuse,
        options.recirculation_journal,
        options.recirculation_model_profile_fingerprint,
        options.alc_artifact,
        options.alc_artifact_sha256,
        options.collect_execution_identity,
        options.learning_profile_id,
    };
}

common_params make_agent_server_context_params(
        const common_agent_server_context_host_config & config) {
    common_params params = {};
    params.model.path = config.context_key.load_key.model;
    params.mmproj.path = config.context_key.load_key.mmproj;
    params.n_predict = -1;
    params.fit_params = config.context_key.load_key.fit_params;
    // Programmatic hosts bypass common_params_parse(), which normally pads
    // this writable buffer for common_fit_params(). Keep the same contract.
    if (params.fit_params) {
        params.tensor_buft_overrides.resize(llama_max_tensor_buft_overrides(), {nullptr, nullptr});
    }
    params.n_gpu_layers = config.context_key.load_key.n_gpu_layers;
    // The project historically used 99 in agent configs as an "all layers"
    // convenience value.  That is unsafe for resident FlyDelta contexts:
    // common_fit_params cannot adjust an explicitly set layer count, so a
    // failed fit would otherwise continue with full offload and no proven
    // device margin for arm/cvec workspaces.  Re-enter the fit path for this
    // legacy full-offload request; exact smaller layer counts remain explicit.
    const bool legacy_full_offload_fit = params.fit_params &&
            config.context_key.load_key.reserve_flydelta_workspace &&
            params.n_gpu_layers >= 99;
    if (legacy_full_offload_fit) {
        params.n_gpu_layers = -1;
    }
    if (server_context_host_trace_enabled()) {
        std::fprintf(stderr,
            "agent server_context host trace: event=offload-resolution"
            " requested_gpu_layers=%d effective_gpu_layers=%d fit_params=%s"
            " workspace_reservation=%s legacy_full_offload_fit=%s\n",
            config.context_key.load_key.n_gpu_layers,
            params.n_gpu_layers,
            params.fit_params ? "true" : "false",
            config.context_key.load_key.reserve_flydelta_workspace ? "true" : "false",
            legacy_full_offload_fit ? "true" : "false");
        std::fflush(stderr);
    }
    params.n_parallel = config.context_key.n_parallel;
    params.n_sequences = config.context_key.n_sequences;
    params.n_ctx = config.context_key.n_ctx;
    params.cpuparams.n_threads = config.context_key.n_threads;
    params.cpuparams_batch.n_threads = config.context_key.n_threads;
    params.verbosity = config.verbosity;
    postprocess_cpu_params(params.cpuparams, nullptr);
    postprocess_cpu_params(params.cpuparams_batch, &params.cpuparams);
    return params;
}

common_params make_agent_server_context_params(
        const common_agent_inference_options & options) {
    return make_agent_server_context_params(make_agent_server_context_host_config(options));
}

common_agent_server_context_host::common_agent_server_context_host()
    : instance(std::make_unique<common_agent_server_context_running_instance>()) {}

common_agent_server_context_host::~common_agent_server_context_host() {
    stop();
}

bool common_agent_server_context_host::start(
        const common_agent_server_context_host_config & config,
        std::string & error) {
    if (config.experimental_recirculation_auto_reuse &&
            (!config.recirculation_journal ||
             config.recirculation_model_profile_fingerprint.empty() ||
             config.context_key.load_key.n_gpu_layers != 0 ||
             config.context_key.n_parallel != 1)) {
        error = "experimental recirculation reuse needs a journal, model fingerprint and isolated CPU slot";
        return false;
    }
    if (!config.alc_artifact.empty() && (!config.context_key.load_key.mmproj.empty() ||
            config.experimental_recirculation_auto_reuse || config.per_sequence_cvec_batch ||
            config.per_sequence_factorized_cvec_batch)) {
        error = "ALC requires an unmodified text-model context without experimental interventions";
        return false;
    }
    server_context_host_trace("start-enter", &config);
    stop();
    initialize_server_context_host_once();

    // Device indices are backend-local and can change when visibility is
    // masked. Record the resolved descriptions rather than inferring a GPU
    // vendor from GGML_VK_VISIBLE_DEVICES or the requested offload count.
    const char * expected_gpu = std::getenv("LLAMA_AGENT_EXPECTED_GPU");
    size_t visible_gpus = 0;
    size_t matching_gpus = 0;
    for (size_t index = 0; index < ggml_backend_dev_count(); ++index) {
        const auto device = ggml_backend_dev_get(index);
        const auto type = ggml_backend_dev_type(device);
        if (type != GGML_BACKEND_DEVICE_TYPE_GPU && type != GGML_BACKEND_DEVICE_TYPE_IGPU) continue;
        ++visible_gpus;
        const std::string description = ggml_backend_dev_description(device);
        if (expected_gpu && description.find(expected_gpu) != std::string::npos) ++matching_gpus;
        if (server_context_host_trace_enabled()) {
            size_t free_bytes = 0, total_bytes = 0;
            ggml_backend_dev_memory(device, &free_bytes, &total_bytes);
            std::fprintf(stderr, "agent server_context host trace: event=visible-device name=%s description=%s free_bytes=%zu total_bytes=%zu\n",
                ggml_backend_dev_name(device), description.c_str(), free_bytes, total_bytes);
        }
    }
    if (expected_gpu && expected_gpu[0] && (visible_gpus != 1 || matching_gpus != 1)) {
        error = "GPU preflight requires exactly one visible GPU matching " + std::string(expected_gpu) +
            "; visible=" + std::to_string(visible_gpus) + " matching=" + std::to_string(matching_gpus);
        return false;
    }

    if (config.context_key.load_key.model.empty()) {
        error = "resident server_context model path is empty";
        return false;
    }
    {
        std::error_code ec;
        const std::filesystem::path model_path(config.context_key.load_key.model);
        if (!std::filesystem::exists(model_path, ec)) {
            error = "resident server_context model does not exist: " + config.context_key.load_key.model;
            return false;
        }
        if (!std::filesystem::is_regular_file(model_path, ec)) {
            error = "resident server_context model is not a regular file: " + config.context_key.load_key.model;
            return false;
        }
    }
    if (!config.context_key.load_key.mmproj.empty()) {
        std::error_code ec;
        const std::filesystem::path mmproj_path(config.context_key.load_key.mmproj);
        if (!std::filesystem::exists(mmproj_path, ec)) {
            error = "resident server_context mmproj does not exist: " + config.context_key.load_key.mmproj;
            return false;
        }
        if (!std::filesystem::is_regular_file(mmproj_path, ec)) {
            error = "resident server_context mmproj is not a regular file: " + config.context_key.load_key.mmproj;
            return false;
        }
    }

    current_config = config;
    current_context_key = config.context_key;
    current_load_key = config.context_key.load_key;
    instance = std::make_unique<common_agent_server_context_running_instance>();
    if (!config.alc_artifact.empty()) {
        try {
            instance->alc = common_agent_alc_adapter::load(config.alc_artifact,
                config.alc_artifact_sha256, current_load_key.model);
        } catch (const std::exception & exception) {
            error = exception.what();
            instance.reset();
            return false;
        }
    }
    instance->server = std::make_unique<server_context>();
    instance->server->set_per_sequence_cvec_batch_enabled(
        config.per_sequence_cvec_batch);
    instance->server->set_per_sequence_factorized_cvec_batch_enabled(
        config.per_sequence_factorized_cvec_batch);
    instance->server->set_teacher_scoring_backend(config.teacher_scoring_backend);
    instance->server->set_agent_trace_enabled(config.agent_trace);
    instance->params = make_agent_server_context_params(config);

    server_context_host_trace("before-load-model", &config);
    if (!instance->server->load_model(instance->params)) {
        error = "failed to load resident server_context model: " + current_load_key.model;
        instance.reset();
        return false;
    }
    if (instance->alc) {
        try {
            instance->alc->bind(instance->server->get_llama_context());
            if (server_context_host_trace_enabled()) {
                std::fprintf(stderr,
                    "agent server_context host trace: event=alc-bound version=%s artifact_sha256=%s layer=%u\n",
                    instance->alc->version().c_str(), config.alc_artifact_sha256.c_str(),
                    instance->alc->predictor().layer);
            }
            LOG_INF("ALC enabled: version=%s artifact_sha256=%s layer=%u (base weights frozen)\n",
                instance->alc->version().c_str(), config.alc_artifact_sha256.c_str(),
                instance->alc->predictor().layer);
        } catch (const std::exception & exception) {
            error = exception.what();
            instance.reset();
            return false;
        }
    }
    if (config.collect_execution_identity) {
        try {
            auto identity = std::make_shared<common_learning_execution_identity>();
            identity->kind = instance->alc ? "alc" : "base";
            identity->model_sha256 = hash_sha256_file(current_load_key.model);
            identity->profile_id = config.learning_profile_id;
            const auto digest = [](const std::string & text) { return hash_sha256_hex(text.data(), text.size()); };
            identity->tokenizer_fingerprint = digest("gguf-tokenizer:" + identity->model_sha256);
            identity->template_fingerprint = digest(common_chat_templates_source(instance->server->get_meta().chat_params.tmpls.get()));
            if (instance->alc) {
                identity->alc_version = instance->alc->version();
                identity->alc_artifact_sha256 = config.alc_artifact_sha256;
            }
            // Hash actual host execution settings once, never per token.
            nlohmann::ordered_json execution{{"model", identity->model_sha256},
                {"template", identity->template_fingerprint}, {"alc", identity->alc_artifact_sha256},
                {"context", llama_n_ctx(instance->server->get_llama_context())},
                {"gpu_layers", instance->params.n_gpu_layers}, {"threads", instance->params.cpuparams.n_threads},
                {"cache_k", int(instance->params.cache_type_k)}, {"cache_v", int(instance->params.cache_type_v)}};
            const auto * loaded_model = llama_get_model(instance->server->get_llama_context());
            execution["effective_gpu_layers"] = loaded_model->n_gpu_layers();
            execution["weight_layer_devices"] = nlohmann::ordered_json::array();
            for (int layer = 0; layer < llama_model_n_layer(loaded_model); ++layer) {
                const auto device = loaded_model->dev_layer(layer);
                execution["weight_layer_devices"].push_back(device ? ggml_backend_dev_name(device) : "none");
            }
            execution["temperature"] = instance->params.sampling.temp;
            execution["sampling_seed_policy"] = instance->params.sampling.seed;
            identity->execution_context_fingerprint = digest(execution.dump());
            instance->execution_identity = std::move(identity);
        } catch (const std::exception & exception) {
            // Identity failure must not change generation or invent a reference.
            LOG_WRN("learning execution identity unavailable: %s\n", exception.what());
        }
    }
    server_context_host_trace("after-load-model", &config);

    instance->loop = std::make_unique<std::thread>([this]() {
        if (server_context_host_trace_enabled()) {
            std::fprintf(stderr, "agent server_context host trace: event=loop-enter\n");
            std::fflush(stderr);
        }
        instance->server->start_loop();
        if (server_context_host_trace_enabled()) {
            std::fprintf(stderr, "agent server_context host trace: event=loop-exit\n");
            std::fflush(stderr);
        }
    });
    instance->running = true;
    server_context_host_trace("start-exit", &config);
    error.clear();
    return true;
}

namespace {
class experimental_recirculation_inference final : public common_agent_inference {
public:
    experimental_recirculation_inference(
            std::unique_ptr<common_agent_inference> inner,
            std::shared_ptr<common_learning_lifecycle_store> journal,
            std::string model_fingerprint)
        : inner_(std::move(inner)), journal_(std::move(journal)),
          model_fingerprint_(std::move(model_fingerprint)) {}

    size_t context_capacity_tokens() const override { return inner_->context_capacity_tokens(); }
    std::optional<size_t> count_context_text_tokens(const std::string & text) const override {
        return inner_->count_context_text_tokens(text);
    }
    bool generate(const common_agent_generation_request & input,
            common_agent_generation_result & result) override {
        if (!input.recirculation_experiment_mode) return inner_->generate(input, result);
        if (!input.scope || input.recirculation_context_key.empty()) {
            result = {};
            result.error_message = "experimental recirculation needs a scope and context key";
            return false;
        }
        auto request = input;
        bool recalled = false;
        std::string error;
        if (!request.recirculation) {
            common_agent_recirculation_request profile;
            if (!common_flydelta_recirculation_recall(*journal_, *request.scope,
                    model_fingerprint_, request.recirculation_context_key,
                    profile, recalled, error)) {
                result = {};
                result.error_message = "recirculation profile recall failed: " + error;
                return false;
            }
            if (recalled) request.recirculation =
                std::make_shared<common_agent_recirculation_request>(profile);
        }
        if (!inner_->generate(request, result)) return false;
        if (result.recirculation_observation) {
            auto observation = std::make_shared<common_agent_recirculation_observation>(
                *result.recirculation_observation);
            observation->recalled_profile = recalled;
            if (observation->committed && request.recirculation &&
                    !common_flydelta_recirculation_remember(*journal_, *request.scope,
                        model_fingerprint_, request.recirculation_context_key,
                        *request.recirculation, *observation, error)) {
                observation->memory_error = error;
            }
            if (recalled && !observation->committed && observation->completed_rounds > 0 &&
                    observation->failure_reason.empty() && request.recirculation &&
                    !common_flydelta_recirculation_suppress(*journal_, *request.scope,
                        model_fingerprint_, request.recirculation_context_key,
                        *request.recirculation, error)) {
                observation->memory_error = error;
            }
            result.recirculation_observation = std::move(observation);
        }
        return true;
    }
    bool score_teacher_forced_choice(const common_agent_teacher_forced_choice_request & request,
            common_agent_teacher_forced_choice_result & result) override {
        return inner_->score_teacher_forced_choice(request, result);
    }
    bool score_teacher_forced_choice_batch(const common_agent_teacher_forced_choice_batch_request & request,
            common_agent_teacher_forced_choice_batch_result & result) override {
        return inner_->score_teacher_forced_choice_batch(request, result);
    }
private:
    std::unique_ptr<common_agent_inference> inner_;
    std::shared_ptr<common_learning_lifecycle_store> journal_;
    std::string model_fingerprint_;
};
} // namespace

bool common_agent_server_context_host::build_inference_session(
        common_agent_inference_session & session,
        std::string & error) const {
    if (server_context_host_trace_enabled()) {
        std::fprintf(stderr, "agent server_context host trace: event=build-inference-session-enter\n");
        std::fflush(stderr);
    }
    if (!instance || !instance->running || !instance->server) {
        error = "server_context host is not running";
        return false;
    }

    auto * context = instance->server->get_llama_context();
    if (!context) {
        error = "server_context host has no active model context";
        return false;
    }
    session = {};
    session.backend = agent_inference_backend::server_context;
    auto meta = instance->server->get_meta();
    session.capabilities.image = meta.chat_params.allow_image;
    session.capabilities.audio = meta.chat_params.allow_audio;
    session.templates = meta.chat_params.tmpls.get();
    session.capabilities.json_schema = true;
    session.capabilities.gbnf_grammar = true;
    // This denotes transport support for model-internal requests; FlyDelta
    // lifecycle and host bindings are configured separately.
    session.capabilities.flydelta_internal = !instance->alc;
    if (session.templates != nullptr) {
        const auto caps = common_chat_templates_get_caps(session.templates);
        session.capabilities.native_tool_calls = caps.value("supports_tool_calls", false);
    }
    session.inference = make_server_context_agent_inference(
        *instance->server,
        instance->params,
        meta.logit_bias_eog,
        session.templates,
        session.capabilities.image,
        session.capabilities.audio,
        llama_model_get_vocab(llama_get_model(context)),
        static_cast<size_t>(meta.slot_n_ctx), bool(instance->alc), instance->execution_identity);
    if (current_config.experimental_recirculation_auto_reuse &&
            current_config.recirculation_journal &&
            !current_config.recirculation_model_profile_fingerprint.empty()) {
        session.inference = std::make_unique<experimental_recirculation_inference>(
            std::move(session.inference), current_config.recirculation_journal,
            current_config.recirculation_model_profile_fingerprint);
    }
    if (server_context_host_trace_enabled()) {
        std::fprintf(stderr, "agent server_context host trace: event=build-inference-session-exit requested_context=%d model_training_context=%d actual_slot_context=%d\n",
            current_config.context_key.n_ctx, meta.model_n_ctx_train, meta.slot_n_ctx);
        std::fflush(stderr);
    }
    error.clear();
    return true;
}

void common_agent_server_context_host::stop() {
    if (!instance || !instance->running) {
        return;
    }
    instance->server->terminate();
    if (instance->loop && instance->loop->joinable()) {
        instance->loop->join();
    }
    instance.reset();
}

server_context & common_agent_server_context_host::server() {
    return *instance->server;
}

const server_context & common_agent_server_context_host::server() const {
    return *instance->server;
}

common_agent_server_flydelta_binding
common_agent_server_flydelta_binding_from_callbacks(
        common_agent_server_flydelta_binding_callbacks callbacks) {
    common_agent_server_flydelta_binding binding;
    binding.primitives = callbacks.primitives;
    binding.teaching_material_runtime = std::move(callbacks.teaching_material_runtime);
    binding.prepare_arm = std::move(callbacks.prepare_arm);
    binding.finalize_arm = std::move(callbacks.finalize_arm);
    binding.score_teacher_forced_margin_batch =
        std::move(callbacks.score_teacher_forced_margin_batch);
    binding.register_evaluator = std::move(callbacks.register_evaluator);
    binding.inspect_teaching_material_group =
        std::move(callbacks.inspect_teaching_material_group);
    binding.run_concept_capture = std::move(callbacks.run_concept_capture);
    binding.run_donor_capture = std::move(callbacks.run_donor_capture);
    binding.run_counterfactual = std::move(callbacks.run_counterfactual);
    binding.run_concept_synthesis = std::move(callbacks.run_concept_synthesis);
    binding.resolve_decision_pair = std::move(callbacks.resolve_decision_pair);
    binding.resolve_output_head_row = std::move(callbacks.resolve_output_head_row);
    binding.run_decision_margin_challenger =
        std::move(callbacks.run_decision_margin_challenger);
    binding.persist_experimental_direction =
        std::move(callbacks.persist_experimental_direction);
    binding.run_representation_augmentation_with_state =
        std::move(callbacks.run_representation_augmentation_with_state);
    return binding;
}

std::function<bool(
        const std::shared_ptr<common_agent_server_context_host> &,
        common_agent_server_flydelta_binding &,
        std::string &)>
common_agent_server_flydelta_binding_factory_from_callbacks(
        common_agent_server_flydelta_binding_callbacks callbacks) {
    auto shared_callbacks = std::make_shared<
        common_agent_server_flydelta_binding_callbacks>(std::move(callbacks));
    return [shared_callbacks](
            const std::shared_ptr<common_agent_server_context_host> & host,
            common_agent_server_flydelta_binding & binding,
            std::string & error) {
        error.clear();
        if (!host) {
            error = "FlyDelta binding factory requires a resident server host";
            return false;
        }
        if (!shared_callbacks->prepare_arm ||
                !shared_callbacks->finalize_arm ||
                !shared_callbacks->register_evaluator) {
            error = "FlyDelta binding factory requires prepare, finalize and evaluator callbacks";
            return false;
        }
        binding = common_agent_server_flydelta_binding_from_callbacks(*shared_callbacks);
        return true;
    };
}

void common_agent_server_context_host_apply_flydelta_arm_execution_contract(
        const common_flydelta_arm_request & arm,
        common_agent_generation_request & request) {
    if (!arm.request_generation) {
        request.options.n_predict = 0;
    } else if (arm.max_generated_tokens != 0) {
        const int max_generated_tokens = static_cast<int>(arm.max_generated_tokens);
        if (request.options.n_predict <= 0 ||
                request.options.n_predict > max_generated_tokens) {
            request.options.n_predict = max_generated_tokens;
        }
    }
}

bool common_agent_server_context_host_run_flydelta_arm_batch(
        const std::shared_ptr<common_agent_server_context_host> & host,
        const common_agent_server_flydelta_binding & binding,
        const bool native_batch,
        const common_flydelta_arm_batch_request & request,
        common_flydelta_arm_batch_result & result,
        std::string & error) {
    const auto wall_start = std::chrono::steady_clock::now();
    error.clear();
    result = {};
    if (!host || !binding.prepare_arm || !binding.finalize_arm) {
        error = "resident FlyDelta host binding is incomplete";
        return false;
    }
    if (!host->config().alc_artifact.empty()) {
        error = "FlyDelta/reference execution requires a context without ALC";
        return false;
    }
    if (!common_flydelta_arm_batch_request_validate(request, error)) {
        return false;
    }

    common_agent_inference_session session;
    if (!host->build_inference_session(session, error) || !session.inference) {
        if (error.empty()) error = "resident FlyDelta host could not build inference session";
        return false;
    }

    std::vector<common_agent_generation_request> generation_requests;
    generation_requests.reserve(request.arms.size());
    const auto prepare_start = std::chrono::steady_clock::now();
    for (const auto & arm : request.arms) {
        common_agent_generation_request generation_request;
        if (!binding.prepare_arm(arm, generation_request, error)) {
            if (error.empty()) error = "resident FlyDelta host failed to prepare an arm";
            return false;
        }
        // The arm contract is authoritative for execution mode.  Callers
        // prepare the model-facing context, tools and optional overlay, but
        // they must not be able to accidentally turn a diagnostic arm into
        // a decoding request by leaving their ordinary n_predict value in
        // the request.  Keep this invariant at the shared resident-host
        // seam so daemon and smoke bindings cannot drift apart.
        common_agent_server_context_host_apply_flydelta_arm_execution_contract(
            arm, generation_request);
        generation_requests.push_back(std::move(generation_request));
    }
    const float prepare_ms = static_cast<float>(std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - prepare_start).count());

    const auto generation_start = std::chrono::steady_clock::now();
    std::vector<common_agent_generation_result> generation_results;
    const bool generation_ok = session.inference->generate_batch(
        generation_requests, generation_results);
    if (!generation_ok || generation_results.size() != request.arms.size()) {
        error = "resident FlyDelta host batch generation returned incomplete results";
        if (generation_results.size() != request.arms.size()) {
            error += " (results=" + std::to_string(generation_results.size()) +
                ", requested=" + std::to_string(request.arms.size()) + ")";
        }
        const size_t diagnostic_count = std::min(
            generation_results.size(), request.arms.size());
        for (size_t index = 0; index < diagnostic_count; ++index) {
            const auto & generation_result = generation_results[index];
            if (common_agent_generation_succeeded(generation_result)) {
                continue;
            }
            error += " arm=" + request.arms[index].arm_id +
                " status=" + std::to_string(static_cast<int>(generation_result.status));
            if (!generation_result.error_message.empty()) {
                error += " detail=" + generation_result.error_message;
            }
        }
        return false;
    }
    const float generation_ms = static_cast<float>(
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - generation_start).count());

    std::vector<common_flydelta_decision_margin> margins(request.arms.size());
    float teacher_forced_ms = 0.0f;
    if (binding.score_teacher_forced_margin_batch) {
        const auto scoring_start = std::chrono::steady_clock::now();
        if (!binding.score_teacher_forced_margin_batch(
                request.arms, generation_requests, *session.inference, margins, error)) {
            if (error.empty()) error = "resident FlyDelta host batch teacher scoring failed";
            return false;
        }
        if (margins.size() != request.arms.size()) {
            error = "resident FlyDelta host batch teacher scoring returned incomplete margins";
            return false;
        }
        teacher_forced_ms = static_cast<float>(
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - scoring_start).count());
    }

    result.schema_version = request.schema_version;
    result.execution_stats.logical_arm_count = request.arms.size();
    const size_t resident_parallelism = static_cast<size_t>(std::max(
        1, host->context_key().n_parallel));
    result.execution_stats.native_batch_used = native_batch && request.arms.size() > 1;
    if (result.execution_stats.native_batch_used) {
        result.execution_stats.physical_batch_count =
            (request.arms.size() + resident_parallelism - 1) / resident_parallelism;
        result.execution_stats.largest_physical_batch = std::min(
            request.arms.size(), resident_parallelism);
    } else {
        result.execution_stats.physical_batch_count = request.arms.size();
        result.execution_stats.largest_physical_batch = request.arms.empty() ? 0 : 1;
    }
    result.execution_stats.model_ms = generation_ms;
    result.execution_stats.host_prepare_ms = prepare_ms;
    result.execution_stats.teacher_forced_ms = teacher_forced_ms;
    result.arms.reserve(request.arms.size());
    const auto finalize_start = std::chrono::steady_clock::now();
    for (size_t index = 0; index < request.arms.size(); ++index) {
        common_flydelta_arm_result arm_result;
        if (!binding.finalize_arm(
                request.arms[index], generation_results[index], arm_result, error)) {
            if (error.empty()) error = "resident FlyDelta host failed to finalize an arm";
            return false;
        }
        if (arm_result.arm_id.empty()) {
            arm_result.arm_id = request.arms[index].arm_id;
        }
        if (arm_result.arm_id != request.arms[index].arm_id) {
            error = "resident FlyDelta host returned an arm identity mismatch";
            return false;
        }
        if (margins[index].available) {
            arm_result.margin = margins[index];
            arm_result.margin_available = true;
            arm_result.margin_total = margins[index].total_delta();
            arm_result.margin_normalized = margins[index].normalized_delta();
        }
        arm_result.execution_metrics.available = true;
        arm_result.execution_metrics.request_generation = request.arms[index].request_generation;
        arm_result.execution_metrics.request_host_verification =
            request.arms[index].request_host_verification;
        // These are measured wall-times for shared physical work. Attribute
        // each batch total once; summing per-arm records must not multiply it.
        if (index == 0) {
            arm_result.execution_metrics.model_ms = generation_ms;
            arm_result.execution_metrics.generation_ms = generation_ms;
            arm_result.execution_metrics.teacher_forced_ms = teacher_forced_ms;
        }
        arm_result.execution_metrics.execution_class =
            request.arms[index].request_generation ? "full" : "diagnostic";
        arm_result.execution_metrics.batched_execution_used =
            request.arms.size() > 1 && native_batch;
        const bool device_batch = generation_results[index].flydelta_device_batch;
        arm_result.execution_metrics.sparse_device_binding_used = device_batch;
        arm_result.execution_metrics.device_resident = device_batch;
        // These counters describe one physical backend binding, shared by all
        // logical arms in the batch. Attribute its cost once so aggregating
        // per-arm results does not multiply the same bind operation.
        if (index == 0) {
            arm_result.execution_metrics.basis_bytes_bound =
                generation_results[index].flydelta_runtime.factorized_basis_bound_bytes;
            arm_result.execution_metrics.basis_host_copy_bytes =
                generation_results[index].flydelta_runtime.factorized_basis_host_copy_bytes;
            arm_result.execution_metrics.coefficient_bytes_bound =
                generation_results[index].flydelta_runtime.factorized_coefficients_bound_bytes;
            arm_result.execution_metrics.composed_overlay_resident_bytes =
                generation_results[index].flydelta_runtime.factorized_overlay_resident_bytes;
            arm_result.execution_metrics.overlay_composition_us =
                generation_results[index].flydelta_runtime.factorized_composition_us;
            arm_result.execution_metrics.basis_upload_count =
                generation_results[index].flydelta_runtime.factorized_basis_upload_count;
            arm_result.execution_metrics.basis_cache_hit =
                generation_results[index].flydelta_runtime.factorized_basis_cache_hit;
            arm_result.execution_metrics.overlay_cache_hit =
                generation_results[index].flydelta_runtime.factorized_overlay_cache_hit;
            arm_result.execution_metrics.overlay_bytes_bound =
                generation_results[index].flydelta_runtime.factorized_binding
                    ? generation_results[index].flydelta_runtime.factorized_overlay_resident_bytes
                    : generation_results[index].flydelta_runtime.cvec_bound_bytes;
            arm_result.execution_metrics.overlay_binding_ms =
                static_cast<float>(generation_results[index].flydelta_runtime.cvec_binding_us) / 1000.0f;
        }
        arm_result.execution_metrics.physical_batch_size =
            generation_results[index].flydelta_runtime.physical_batch_size;
        arm_result.execution_metrics.factorized_binding_used =
            generation_results[index].flydelta_runtime.factorized_binding;
        if (!generation_results[index].flydelta_runtime.fallback_reason.empty()) {
            arm_result.execution_metrics.fallback_reason =
                generation_results[index].flydelta_runtime.fallback_reason;
        }
        if (generation_requests[index].flydelta_activation) {
            const auto & activation = *generation_requests[index].flydelta_activation;
            if (!activation.factorized_fallback_reason.empty()) {
                arm_result.execution_metrics.fallback_reason = activation.factorized_fallback_reason;
            }
            if (activation.factorized_overlay.enabled) {
                arm_result.execution_metrics.overlay_representation =
                    generation_results[index].flydelta_runtime.factorized_binding
                        ? "factorized" : "sparse_fallback";
                if (index == 0) {
                    arm_result.execution_metrics.basis_bytes_to_device =
                        generation_results[index].flydelta_runtime.factorized_basis_host_copy_bytes;
                    arm_result.execution_metrics.coefficient_bytes_to_device =
                        generation_results[index].flydelta_runtime.factorized_coefficients_bound_bytes;
                    arm_result.execution_metrics.overlay_bytes_to_device =
                        generation_results[index].flydelta_runtime.factorized_binding
                            ? 0
                            : generation_results[index].flydelta_runtime.cvec_bound_bytes;
                }
                if (generation_results[index].flydelta_runtime.factorized_binding) {
                    arm_result.execution_metrics.materialized_overlay_bytes =
                        generation_results[index].flydelta_runtime.factorized_overlay_resident_bytes;
                } else {
                    arm_result.execution_metrics.materialized_overlay_bytes =
                        generation_results[index].flydelta_runtime.cvec_bound_bytes;
                }
            } else if (activation.sparse_overlay.enabled) {
                const auto & sparse = activation.sparse_overlay;
                arm_result.execution_metrics.overlay_representation = "sparse";
                arm_result.execution_metrics.materialized_overlay_bytes =
                    sparse.data.size() * sizeof(float);
                arm_result.execution_metrics.overlay_bytes_to_device =
                    sparse.layer_indices.size() * sizeof(uint32_t) +
                    arm_result.execution_metrics.materialized_overlay_bytes;
            } else if (activation.overlay.enabled) {
                arm_result.execution_metrics.overlay_representation = "dense";
                arm_result.execution_metrics.materialized_overlay_bytes =
                    activation.overlay.data.size() * sizeof(float);
                arm_result.execution_metrics.overlay_bytes_to_device =
                    arm_result.execution_metrics.materialized_overlay_bytes;
            }
        }
        if (generation_results[index].flydelta_capture) {
            arm_result.execution_metrics.capture_bytes_to_host =
                generation_results[index].flydelta_capture->values.size() * sizeof(float);
        }
        if (arm_result.execution_metrics.execution_path ==
                common_flydelta_arm_execution_metrics::path::unknown) {
            arm_result.execution_metrics.execution_path =
                request.arms.size() > 1 && native_batch && device_batch
                    ? common_flydelta_arm_execution_metrics::path::device_batch
                    : request.arms.size() > 1 && native_batch
                    ? common_flydelta_arm_execution_metrics::path::backend_batch
                    : request.arms.size() > 1
                        ? common_flydelta_arm_execution_metrics::path::scalar_fallback
                        : common_flydelta_arm_execution_metrics::path::scalar;
            if (request.arms.size() > 1 && !native_batch &&
                    arm_result.execution_metrics.fallback_reason.empty()) {
                arm_result.execution_metrics.fallback_reason =
                    "per_sequence_cvec_batch_not_enabled";
            }
        }
        result.arms.push_back(std::move(arm_result));
    }
    result.execution_stats.finalize_ms = static_cast<float>(std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - finalize_start).count());
    result.execution_stats.wall_ms = static_cast<float>(std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - wall_start).count());
    return common_flydelta_arm_batch_result_validate(result, request, error);
}

std::shared_ptr<const common_flydelta_model_host>
common_agent_server_context_host_make_flydelta_model_host(
        std::shared_ptr<common_agent_server_context_host> host,
        common_agent_server_flydelta_binding binding,
        std::string & error) {
    error.clear();
    if (!host || !binding.prepare_arm || !binding.finalize_arm ||
            !binding.register_evaluator) {
        error = "resident FlyDelta host binding requires arm and evaluator callbacks";
        return {};
    }

    const bool native_batch = host->server().per_sequence_cvec_batch_enabled() &&
        host->context_key().n_parallel > 1;
    auto model_host = std::make_shared<common_flydelta_model_host>();
    model_host->capabilities = binding.primitives;
    model_host->capabilities.teacher_forced_scoring =
        binding.primitives.teacher_forced_scoring &&
        static_cast<bool>(binding.score_teacher_forced_margin_batch);
    model_host->capabilities.bounded_arm_batch = native_batch;
    model_host->batch_capacity.max_arms_per_batch = native_batch
        ? static_cast<size_t>(std::max(1, host->context_key().n_parallel))
        : 1;
    model_host->batch_capacity.max_inflight_batches = 1;
    model_host->run_bounded_arm_batch = [host, binding, native_batch](
            const common_flydelta_arm_batch_request & request,
            common_flydelta_arm_batch_result & result,
            std::string & callback_error) {
        return common_agent_server_context_host_run_flydelta_arm_batch(
            host, binding, native_batch, request, result, callback_error);
    };
    model_host->run_bounded_arm = [host, binding](
            const common_flydelta_arm_request & request,
            common_flydelta_arm_result & result,
            std::string & callback_error) {
        common_flydelta_arm_batch_request batch;
        batch.arms.push_back(request);
        common_flydelta_arm_batch_result batch_result;
        if (!common_agent_server_context_host_run_flydelta_arm_batch(
                host, binding, false, batch, batch_result, callback_error) ||
                batch_result.arms.size() != 1) {
            return false;
        }
        result = std::move(batch_result.arms.front());
        return true;
    };
    auto teaching_material_runtime = std::move(binding.teaching_material_runtime);
    auto inspect_teaching_material_group = std::move(binding.inspect_teaching_material_group);
    if (!inspect_teaching_material_group && teaching_material_runtime) {
        const auto material_runtime = teaching_material_runtime;
        inspect_teaching_material_group = [material_runtime](
                const std::string & group_ref,
                bool & relation_set_ready,
                bool & trajectory_material_ready,
                std::string & callback_error) {
            return material_runtime->inspect_group(
                group_ref, relation_set_ready, trajectory_material_ready, callback_error);
        };
    }
    model_host->register_evaluator = [register_evaluator = std::move(binding.register_evaluator),
            inspect_teaching_material_group = std::move(inspect_teaching_material_group),
            run_concept_capture = std::move(binding.run_concept_capture),
            run_donor_capture = std::move(binding.run_donor_capture),
            run_counterfactual = std::move(binding.run_counterfactual),
            run_concept_synthesis = std::move(binding.run_concept_synthesis),
            resolve_decision_pair = std::move(binding.resolve_decision_pair),
            resolve_output_head_row = std::move(binding.resolve_output_head_row),
            run_decision_margin_challenger =
                std::move(binding.run_decision_margin_challenger),
            persist_experimental_direction =
                std::move(binding.persist_experimental_direction),
            run_representation_augmentation_with_state =
                std::move(binding.run_representation_augmentation_with_state),
            teaching_material_runtime = std::move(teaching_material_runtime)](
            common_flydelta_evaluator_config & config,
            common_flydelta_evaluator_callbacks & callbacks,
            std::string & callback_error) {
        if (!register_evaluator(config, callbacks, callback_error)) return false;
        if (inspect_teaching_material_group) {
            callbacks.inspect_teaching_material_group = inspect_teaching_material_group;
        }
        if (run_concept_capture) {
            callbacks.run_concept_capture = [run_concept_capture, teaching_material_runtime](
                    const common_flydelta_experiment_job & job,
                    std::vector<std::string> & trajectory_refs,
                    std::string & capture_error) {
                if (!run_concept_capture(job, trajectory_refs, capture_error)) return false;
                // The scoped capture producer persists relation/layer/set
                // bindings. Never feed multi-layer material into the legacy
                // single-layer readiness accumulator.
                if (!job.concept_localization.layers.empty()) return true;
                if (!teaching_material_runtime) return true;
                if (job.teaching_material_group_ref.empty()) {
                    capture_error = "FlyDelta concept capture requires a teaching material group";
                    return false;
                }
                for (const auto & trajectory_ref : trajectory_refs) {
                    if (trajectory_ref.empty() || trajectory_ref.size() > 512) {
                        capture_error = "FlyDelta concept capture returned an invalid trajectory reference";
                        return false;
                    }
                }
                for (const auto & trajectory_ref : trajectory_refs) {
                    if (!teaching_material_runtime->observe_trajectory(
                            job.teaching_material_group_ref, trajectory_ref, capture_error)) {
                        return false;
                    }
                }
                return true;
                };
        }
        if (run_donor_capture) {
            callbacks.run_donor_capture = run_donor_capture;
        }
        if (run_counterfactual) {
            callbacks.run_counterfactual = run_counterfactual;
        }
        if (run_concept_synthesis) {
            callbacks.run_concept_synthesis = run_concept_synthesis;
        }
        if (resolve_decision_pair) {
            callbacks.resolve_decision_pair = resolve_decision_pair;
        }
        if (resolve_output_head_row) {
            callbacks.resolve_output_head_row = resolve_output_head_row;
        }
        if (run_decision_margin_challenger) {
            callbacks.run_decision_margin_challenger = run_decision_margin_challenger;
        }
        if (persist_experimental_direction) {
            callbacks.persist_experimental_direction = persist_experimental_direction;
        }
        if (run_representation_augmentation_with_state) {
            callbacks.run_representation_augmentation_with_state =
                run_representation_augmentation_with_state;
        }
        return true;
    };
    error.clear();
    return model_host;
}
