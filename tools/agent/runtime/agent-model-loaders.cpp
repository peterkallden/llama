#include "agent-model-loaders.h"

#include "agent-server-context-host.h"

#include "common.h"
#include "server-context.h"

#include <filesystem>
#include <mutex>
#include <cstdlib>

namespace {

bool regular_file(const std::string & path, const char * label, std::string & error) {
    std::error_code ec;
    const std::filesystem::path file(path);
    if (!std::filesystem::exists(file, ec) ||
            !std::filesystem::is_regular_file(file, ec)) {
        error = std::string("resident ") + label + " is not a regular file: " + path;
        return false;
    }
    return true;
}

void initialize_llama_once() {
    static std::once_flag once;
    std::call_once(once, []() {
        common_init();
        llama_backend_init();
        llama_numa_init(GGML_NUMA_STRATEGY_DISABLED);
    });
}

} // namespace

common_agent_runtime_loaded_model::~common_agent_runtime_loaded_model() {
    server_context_host.reset();
    chat_templates.reset();
    if (model != nullptr) {
        llama_model_free(model);
        model = nullptr;
    }
}

bool common_agent_runtime_cli_model_loader::load(
        const common_agent_model_selection & selection,
        std::shared_ptr<common_agent_runtime_resident_model> & model,
        std::string & error) {
    model.reset();
    if (selection.backend != "cli") {
        error = "CLI model loader received a non-CLI profile";
        return false;
    }
    if (!selection.mmproj.empty()) {
        error = "CLI model loader does not support mmproj yet; use server-context";
        return false;
    }
    if (!regular_file(selection.path, "model", error)) return false;

    initialize_llama_once();
    auto loaded = std::make_shared<common_agent_runtime_loaded_model>();
    loaded->selection = selection;
    llama_model_params params = llama_model_default_params();
    params.n_gpu_layers = config_.n_gpu_layers;
    loaded->model = llama_model_load_from_file(selection.path.c_str(), params);
    if (loaded->model == nullptr) {
        error = "failed to load CLI model: " + selection.path;
        return false;
    }
    loaded->model_n_embd = static_cast<size_t>(llama_model_n_embd(loaded->model));
    loaded->model_n_layers = static_cast<size_t>(llama_model_n_layer(loaded->model));
    loaded->chat_templates = common_chat_templates_init(loaded->model, "");
    if (!loaded->chat_templates) {
        error = "failed to initialize CLI chat templates: " + selection.path;
        return false;
    }
    model = std::move(loaded);
    error.clear();
    return true;
}

bool common_agent_runtime_server_context_model_loader::load(
        const common_agent_model_selection & selection,
        std::shared_ptr<common_agent_runtime_resident_model> & model,
        std::string & error) {
    model.reset();
    if (selection.backend != "server-context") {
        error = "server-context model loader received a non-server-context profile";
        return false;
    }
    if (!regular_file(selection.path, "model", error)) return false;
    if (!selection.mmproj.empty() && !regular_file(selection.mmproj, "mmproj", error)) {
        return false;
    }

    initialize_llama_once();
    common_agent_inference_options options;
    options.model = selection.path;
    options.mmproj = selection.mmproj;
    options.n_gpu_layers = config_.n_gpu_layers;
    options.fit_params = config_.fit_params;
    options.n_threads = config_.n_threads;
    options.context_size_tokens = selection.context_size_tokens;
    options.n_parallel = selection.n_parallel;
    options.n_sequences = selection.n_sequences;
    options.per_sequence_cvec_batch = config_.per_sequence_cvec_batch;
    options.per_sequence_factorized_cvec_batch =
        config_.per_sequence_factorized_cvec_batch;
    options.teacher_scoring_backend = config_.teacher_scoring_backend;
    options.agent_trace = config_.agent_trace;
    options.collect_execution_identity = config_.collect_execution_identity;
    options.learning_profile_id = selection.profile_id;
    options.reserve_flydelta_workspace = config_.reserve_flydelta_workspace;
    if (!config_.alc_profile.empty() && selection.profile_id == config_.alc_profile) {
        if (!selection.adapters.empty() || !selection.sidebands.empty()) {
            error = "ALC cannot combine with model overlays";
            return false;
        }
        options.alc_artifact = config_.alc_artifact;
        options.alc_artifact_sha256 = config_.alc_artifact_sha256;
    }
    auto host = std::make_shared<common_agent_server_context_host>();
    if (!host->start(make_agent_server_context_host_config(options), error)) {
        if (!options.alc_artifact.empty() || !config_.allow_flydelta_scalar_fallback ||
                options.n_parallel <= 1 || options.n_sequences <= 1) {
            return false;
        }
        // The low auto-batch profile is an optimization. If the resident
        // context cannot allocate it, retry once with the same model and a
        // scalar context rather than failing FlyDelta startup.
        options.n_parallel = 1;
        options.n_sequences = 1;
        options.per_sequence_cvec_batch = false;
        options.per_sequence_factorized_cvec_batch = false;
        if (!host->start(make_agent_server_context_host_config(options), error)) {
            return false;
        }
    }

    const auto * context = host->server().get_llama_context();
    const auto * loaded_model = context == nullptr ? nullptr : llama_get_model(context);
    if (loaded_model == nullptr || llama_model_n_embd(loaded_model) <= 0 ||
            llama_model_n_layer(loaded_model) <= 0) {
        host->stop();
        error = "server-context model loader could not read resident model geometry: " + selection.path;
        return false;
    }

    auto loaded = std::make_shared<common_agent_runtime_loaded_model>();
    loaded->selection = selection;
    loaded->selection.n_parallel = options.n_parallel;
    loaded->selection.n_sequences = options.n_sequences;
    loaded->model_n_embd = static_cast<size_t>(llama_model_n_embd(loaded_model));
    loaded->model_n_layers = static_cast<size_t>(llama_model_n_layer(loaded_model));
    loaded->server_context_host = std::move(host);
    model = std::move(loaded);
    error.clear();
    return true;
}

bool common_agent_runtime_http_model_loader::load(
        const common_agent_model_selection & selection,
        std::shared_ptr<common_agent_runtime_resident_model> & model,
        std::string & error) {
    model.reset();
    if (selection.backend != "http") {
        error = "HTTP model loader received a non-HTTP profile";
        return false;
    }
    if (selection.endpoint.empty()) { error = "HTTP model profile is missing endpoint"; return false; }
    if (selection.model_id.empty()) { error = "HTTP model profile is missing model_id"; return false; }
    if (selection.context_size_tokens == 0) { error = "HTTP model profile requires context_size"; return false; }
    if (!selection.token_env.empty()) {
        const char * token = std::getenv(selection.token_env.c_str());
        if (token == nullptr || token[0] == '\0') {
            error = "HTTP model profile bearer-token environment variable is unset";
            return false;
        }
    }
    if (!selection.adapters.empty() || !selection.sidebands.empty()) {
        error = "HTTP model profiles do not support local adapter or FlyDelta sideband overlays";
        return false;
    }
    auto loaded = std::make_shared<common_agent_runtime_loaded_model>();
    loaded->selection = selection;
    model = std::move(loaded);
    error.clear();
    return true;
}

std::shared_ptr<common_agent_runtime_loaded_model>
common_agent_runtime_loaded_model_cast(
        const std::shared_ptr<common_agent_runtime_resident_model> & model) {
    return std::dynamic_pointer_cast<common_agent_runtime_loaded_model>(model);
}
