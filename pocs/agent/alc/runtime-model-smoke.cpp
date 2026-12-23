// Explicit model integration probe, never registered as an automatic CTest.
#include "../../../tools/agent/runtime/agent-alc-adapter.h"
#include "../../../tools/agent/runtime/agent-server-context-host.h"
#include "../../../tools/agent/runtime/agent-model-loaders.h"
#include "../../../src/llama-ext.h"
#include "common.h"
#include "agent/agent-residual-patch.h"
#include "ggml-backend.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

using json = nlohmann::json;
struct capture {
    std::string input_name, output_name;
    std::vector<float> input, output;
    std::string error;
    static bool callback(ggml_tensor * tensor, bool ask, void * data) noexcept {
        auto & self = *static_cast<capture *>(data);
        const bool input = tensor->name == self.input_name;
        if (!input && tensor->name != self.output_name) return !ask;
        if (ask) return true;
        try {
            if (tensor->type != GGML_TYPE_F32 || !ggml_is_contiguous(tensor)) throw std::runtime_error("unexpected boundary layout");
            auto & values = input ? self.input : self.output;
            values.resize(size_t(ggml_nelements(tensor)));
            ggml_backend_tensor_get(tensor, values.data(), 0, ggml_nbytes(tensor));
        } catch (const std::exception & exception) { self.error = exception.what(); }
        return true;
    }
};
static void require(bool ok, const std::string & error) { if (!ok) throw std::runtime_error(error); }

int main(int argc, char ** argv) {
    try {
        require(argc == 6, "usage: llama-alc-runtime-smoke MODEL ARTIFACT SHA256 GPU_LAYERS REPORT");
        const int gpu_layers = std::stoi(argv[4]);
        common_init(); llama_backend_init();
        auto adapter = common_agent_alc_adapter::load(argv[2], argv[3], argv[1]);
        json report = {{"schema", "alc-runtime-smoke.v1"}, {"artifact_sha256", argv[3]},
            {"version", adapter->version()}, {"gpu_layers", gpu_layers}};
        {
            capture observer;
            observer.input_name = "ffn_inp-" + std::to_string(adapter->predictor().layer);
            observer.output_name = "ffn_out-" + std::to_string(adapter->predictor().layer);
            common_params params;
            params.model.path = argv[1]; params.n_gpu_layers = gpu_layers;
            params.fit_params = false; params.n_ctx = 512; params.n_batch = 64; params.n_ubatch = 64;
            params.cpuparams.n_threads = 8; params.cpuparams_batch.n_threads = 8;
            params.cb_eval = capture::callback; params.cb_eval_user_data = &observer;
            auto initialized = common_init_from_params(params);
            auto * context = initialized->context();
            require(context != nullptr, "model context initialization failed");
            const auto * vocab = llama_model_get_vocab(initialized->model());
            auto tokens = common_tokenize(vocab, "The quick brown fox jumps over the lazy dog.", true, false);
            require(tokens.size() >= 6, "insufficient probe tokens");
            auto execute = [&](bool record) {
                llama_memory_clear(llama_get_memory(context), true);
                std::vector<float> logits;
                json frames = json::array();
                // A prompt batch followed by multiple teacher-forced decode steps.
                for (size_t offset = 0; offset < tokens.size();) {
                    const size_t count = offset == 0 ? 4 : 1;
                    common_batch batch(context);
                    for (size_t j = 0; j < count; ++j) batch.add(tokens[offset+j], int(offset+j), 0, j+1 == count);
                    observer.input.clear(); observer.output.clear(); observer.error.clear();
                    const int status = llama_process(context, LLAMA_PROCESS_TYPE_DECODE, batch.get());
                    llama_synchronize(context);
                    require(status == 0 && observer.error.empty(), "decode/boundary capture failed: " + observer.error);
                    const float * values = llama_get_logits_ith(context, -1);
                    require(values != nullptr, "missing logits");
                    logits.insert(logits.end(), values, values + llama_vocab_n_tokens(vocab));
                    if (record) frames.push_back({{"tokens", count}, {"columns", observer.input.size()/size_t(llama_model_n_embd(initialized->model()))}, {"before", observer.input}, {"predicted", observer.output}});
                    offset += count;
                }
                return std::make_pair(std::move(logits), std::move(frames));
            };
            std::cerr << "probe: original reference\n";
            auto baseline = execute(false);
            llama_set_ffn_predictor(context, nullptr);
            auto disabled = execute(false);
            require(baseline.first == disabled.first, "disabled logits differ from reference");
            std::cerr << "probe: active predictor\n";
            adapter->bind(context);
            auto active = execute(true);
            llama_set_ffn_predictor(context, nullptr);
            std::cerr << "probe: restored reference\n";
            auto restored = execute(false);
            require(baseline.first == restored.first, "reference logits changed after detach");
            require(active.first != baseline.first, "active graph did not change logits");
            report["disabled_logits_bitwise_equal"] = true;
            report["restored_logits_bitwise_equal"] = true;
            report["active_logits_changed"] = true;
            report["frames"] = std::move(active.second);
        }
        { std::ofstream partial(argv[5]); partial << report.dump(2) << '\n'; }
        std::cerr << "probe: production resident loader\n";
        // Exercise the same loader and host used by the daemon's selected profile.
        common_agent_runtime_model_loader_config config;
        config.collect_execution_identity = true; config.learning_profile_id = "probe";
        config.n_gpu_layers = gpu_layers; config.n_threads = 8; config.fit_params = false;
        config.alc_profile = "probe"; config.alc_artifact = argv[2]; config.alc_artifact_sha256 = argv[3];
        common_agent_runtime_server_context_model_loader loader(config);
        common_agent_model_selection selection;
        selection.profile_id = "probe"; selection.backend = "server-context"; selection.path = argv[1];
        selection.context_size_tokens = 1024; selection.n_parallel = 2; selection.n_sequences = 2;
        std::shared_ptr<common_agent_runtime_resident_model> resident;
        std::string error;
        require(loader.load(selection, resident, error), error);
        auto loaded = common_agent_runtime_loaded_model_cast(resident);
        require(bool(loaded) && bool(loaded->server_context_host), "missing resident host");
        auto & host = *loaded->server_context_host;
        require(host.config().alc_artifact_sha256 == argv[3], "activation was not forwarded");
        common_agent_inference_session session;
        require(host.build_inference_session(session, error), error);
        require(!session.capabilities.flydelta_internal, "adapted context advertises reference capture");
        common_agent_generation_request request;
        request.messages = {{"user", "Reply with the word Hello."}};
        request.options.n_predict = 8; request.options.n_threads = 8;
        request.grammar = "root ::= \"Hello\"";
        common_agent_generation_result first, repeated;
        require(session.inference->generate(request, first), first.error_message);
        require(first.execution_identity && common_learning_execution_known(*first.execution_identity) &&
            first.execution_identity->kind == "alc" && first.execution_identity->alc_version == adapter->version(),
            "missing/mismatched adapted execution identity");
        auto intervened = request;
        auto patch = std::make_shared<common_agent_residual_patch_request>();
        patch->layer = adapter->predictor().layer;
        patch->absolute_position = 0;
        patch->identity = "alc-intervention-guard-probe";
        patch->values.assign(size_t(adapter->predictor().input_mean->ne[0]), 0.0f);
        intervened.residual_patch = patch;
        common_agent_generation_result rejected;
        require(!session.inference->generate(intervened, rejected) && rejected.error_message.find("ALC") != std::string::npos,
            "wrong rejection path for internal intervention");
        std::vector<common_agent_generation_result> blocked_batch;
        require(!session.inference->generate_batch({request, intervened}, blocked_batch) &&
            blocked_batch.size() == 2 && blocked_batch[1].error_message.find("ALC") != std::string::npos,
            "batched generation accepted another internal intervention");
        common_agent_generation_request other = request;
        other.messages = {{"user", "Reply with the number seven."}};
        other.grammar = "root ::= \"7\"";
        common_agent_generation_result other_result;
        require(session.inference->generate(other, other_result), other_result.error_message);
        require(session.inference->generate(request, repeated), repeated.error_message);
        require(first.content == repeated.content, "requests changed immutable predictor state");
        std::vector<common_agent_generation_result> batch_results;
        require(session.inference->generate_batch({request, other}, batch_results), "batched host generation failed");
        require(batch_results.size() == 2 && batch_results[0].content == first.content &&
            batch_results[1].content == other_result.content, "batched sequence outputs differ");
        for (const auto & output : batch_results) require(output.execution_identity &&
            output.execution_identity->execution_context_fingerprint == first.execution_identity->execution_context_fingerprint,
            "batch execution identity differs");
        report["resident_host"] = {{"activated", true}, {"execution_identity_verified", true}, {"reference_capture_disabled", true},
            {"intervention_rejected", true}, {"batched_intervention_rejected", true}, {"repeated_request_equal", true}, {"two_sequence_batch_equal", true},
            {"constrained_format_smoke_only", true},
            {"answer", first.content}, {"other_answer", other_result.content}};
        host.stop();
        std::ofstream out(argv[5]); out << report.dump(2) << '\n';
        require(bool(out), "report write failed");
        return 0;
    } catch (const std::exception & exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
