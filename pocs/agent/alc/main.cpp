#include "arg.h"
#include "common.h"
#include "ggml-backend.h"
#include "llama.h"
#include "llama-model.h"
#include "native/reference-input.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>

using json = nlohmann::ordered_json;

struct observer {
    std::set<int> layers;
    std::map<int, std::vector<float>> attention_before, attention_after, ffn_after;
    size_t width = 0;
    bool active = true;
    std::string error;
    size_t bytes = 0;
    double readback_seconds = 0;

    std::vector<float> read(const ggml_tensor * t) {
        if (!t || !t->buffer || !t->data || t->type != GGML_TYPE_F32 ||
                t->ne[0] != int64_t(width) || t->ne[1] != 1 || t->ne[2] != 1 || t->ne[3] != 1 ||
                !ggml_is_contiguous(t)) {
            throw std::runtime_error("unsupported residual tensor layout");
        }
        if (width * sizeof(float) > 64U * 1024U * 1024U - bytes) {
            throw std::runtime_error("64 MiB capture readback budget exceeded");
        }
        std::vector<float> values(width);
        const auto start = std::chrono::steady_clock::now();
        ggml_backend_tensor_get(t, values.data(), 0, width * sizeof(float));
        readback_seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        for (float v : values) {
            if (!std::isfinite(v)) throw std::runtime_error("non-finite residual");
        }
        bytes += width * sizeof(float);
        return values;
    }

    static bool callback(ggml_tensor * t, bool ask, void * data) noexcept {
        auto & self = *static_cast<observer *>(data);
        if (!self.active) return false;
        try {
            for (int layer : self.layers) {
                const std::string suffix = "-" + std::to_string(layer);
                const bool attention = std::string(t->name) == "ffn_inp" + suffix;
                const bool ffn = std::string(t->name) == "l_out" + suffix;
                if (!attention && !ffn) continue;
                if (ask) return true;
                if (attention) {
                    if (t->op != GGML_OP_ADD || self.attention_after.count(layer)) {
                        throw std::runtime_error("unexpected attention boundary");
                    }
                    // The allocator may reuse ADD input storage for its output.
                    if (!t->src[1] || t->src[1]->data == t->data) {
                        throw std::runtime_error("attention input storage was reused by ADD");
                    }
                    self.attention_before[layer] = self.read(t->src[1]);
                    self.attention_after[layer] = self.read(t);
                } else {
                    if (t->op != GGML_OP_ADD || self.ffn_after.count(layer)) {
                        throw std::runtime_error("unexpected FFN boundary (intervention active?)");
                    }
                    self.ffn_after[layer] = self.read(t);
                }
                return true;
            }
        } catch (const std::exception & e) {
            self.error = e.what();
        } catch (...) {
            self.error = "observer callback failed";
        }
        return !ask;
    }

    void begin() {
        attention_before.clear();
        attention_after.clear();
        ffn_after.clear();
        error.clear();
    }
};

static std::string metadata(llama_model * model, const char * key) {
    char value[4096];
    const int n = llama_model_meta_val_str(model, key, value, sizeof(value));
    if (n < 0 || size_t(n) >= sizeof(value)) throw std::runtime_error("missing/oversized model metadata");
    return std::string(value, size_t(n));
}

static json observation(const std::vector<float> & before, const std::vector<float> & after) {
    if (before.size() != after.size()) throw std::runtime_error("unaligned residuals");
    std::vector<float> delta(before.size());
    double b2 = 0, a2 = 0, d2 = 0, dot = 0;
    for (size_t i = 0; i < before.size(); ++i) {
        delta[i] = after[i] - before[i];
        if (!std::isfinite(delta[i])) throw std::runtime_error("residual difference overflow");
        b2 += double(before[i]) * before[i];
        a2 += double(after[i]) * after[i];
        d2 += double(delta[i]) * delta[i];
        dot += double(before[i]) * after[i];
    }
    json result = {{"before", before}, {"after", after}, {"delta", delta}, {"delta_l2", std::sqrt(d2)}};
    result["relative_delta"] = b2 > 0 ? json(std::sqrt(d2 / b2)) : json(nullptr);
    result["cosine"] = b2 > 0 && a2 > 0 ? json(dot / std::sqrt(b2 * a2)) : json(nullptr);
    return result;
}

int main(int argc, char ** argv) {
    try {
        std::string cases_path, output_path;
        bool disabled = false, endpoint_only = false, chat = false, preflight = false;
        size_t max_prompt_tokens = 64;
        std::vector<char *> args{argv[0]};
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--alc-disabled") disabled = true;
            else if (arg == "--alc-endpoint-only") endpoint_only = true;
            else if (arg == "--alc-chat") chat = true;
            else if (arg == "--alc-preflight") preflight = true;
            else if (arg == "--alc-max-prompt-tokens") {
                if (++i == argc) throw std::runtime_error("missing prompt token bound");
                max_prompt_tokens = std::stoul(argv[i]);
                if (max_prompt_tokens < 1 || max_prompt_tokens > 4096) throw std::runtime_error("invalid prompt token bound");
            }
            else if (arg == "--alc-cases" || arg == "--alc-output") {
                if (++i == argc) throw std::runtime_error("missing ALC argument");
                (arg == "--alc-cases" ? cases_path : output_path) = argv[i];
            } else args.push_back(argv[i]);
        }
        if (cases_path.empty() || output_path.empty()) {
            throw std::runtime_error("requires --alc-cases CASES.jsonl --alc-output OUTPUT.jsonl (plus standard model options)");
        }
        common_init();
        common_params params;
        if (!common_params_parse(int(args.size()), args.data(), params, LLAMA_EXAMPLE_COMMON)) return 1;
        if (!params.lora_adapters.empty() || !params.control_vectors.empty()) {
            throw std::runtime_error("reference observer does not admit adapters or control vectors");
        }
        params.warmup = false;
        params.n_batch = endpoint_only ? 128 : 1;
        params.n_ubatch = params.n_batch;
        observer capture;
        if (!disabled) {
            params.cb_eval = observer::callback;
            params.cb_eval_user_data = &capture;
        }
        llama_backend_init();
        auto init = common_init_from_params(params);
        auto * model = init->model();
        auto * ctx = init->context();
        if (!model || !ctx) throw std::runtime_error("model/context initialization failed");
        const auto architecture = metadata(model, "general.architecture");
        if (architecture != "qwen2" && architecture != "qwen3") {
            throw std::runtime_error("initial capture layout supports only dense qwen2/qwen3");
        }
        auto templates = chat ? common_chat_templates_init(model, "") : common_chat_templates_ptr{};
        capture.width = size_t(llama_model_n_embd(model));
        const int depth = llama_model_n_layer(model);
        if (!capture.width || capture.width > 65536 || depth < 3) throw std::runtime_error("unsupported model dimensions");
        capture.layers = {0, depth / 2, depth - 2};
        std::ifstream input(cases_path);
        std::ofstream output(output_path, std::ios::out | std::ios::trunc);
        if (!input || !output) throw std::runtime_error("cannot open cases/output");
        std::vector<std::string> layer_devices;
        for (int i = 0; i < llama_model_n_layer(model); ++i) {
            const auto dev = model->dev_layer(i);
            layer_devices.push_back(dev ? ggml_backend_dev_name(dev) : "none");
        }
        auto manifest = json({{"kind", "manifest"}, {"schema", "alc-observations.v1"},
            {"layout", "qwen2-qwen3-single-token-reference.v1"}, {"architecture", architecture},
            {"width", capture.width}, {"layers", capture.layers}, {"disabled", disabled},
            {"model_path", params.model.path}, {"quantization", metadata(model, "general.file_type")},
            {"tokenizer", metadata(model, "tokenizer.ggml.model")},
            {"cache_type_k", ggml_type_name(params.cache_type_k)}, {"cache_type_v", ggml_type_name(params.cache_type_v)},
            {"layer_devices", layer_devices}, {"effective_n_gpu_layers", model->n_gpu_layers()},
            {"template_applied", chat}, {"reference_execution", true}});
        if (endpoint_only) manifest["layout"] = "qwen2-qwen3-endpoint-reference.v1";
        if (endpoint_only || max_prompt_tokens != 64 || chat) {
            manifest["max_prompt_tokens"] = max_prompt_tokens;
            manifest["prefill_batch"] = params.n_batch;
            manifest["chat_template"] = chat ? common_chat_templates_source(templates.get()) : "";
            manifest["enable_thinking"] = false;
        }
        output << manifest.dump() << '\n';
        std::set<std::string> scenarios;
        std::string line;
        size_t count = 0;
        const auto start = std::chrono::steady_clock::now();
        while (std::getline(input, line)) {
            if (line.empty()) continue;
            if (line.size() > (chat ? 262144U : 16384U) || ++count > 128) throw std::runtime_error("case budget exceeded");
            const auto c = json::parse(line);
            const auto scenario = c.at("scenario").get<std::string>();
            const auto split = c.at("split").get<std::string>();
            const auto text = chat ? std::string{} : c.at("text").get<std::string>();
            if (scenario.empty() || scenario.size() > 256 || !scenarios.insert(scenario).second ||
                    (split != "train" && split != "discovery" && split != "calibration" && split != "validation" && split != "evaluation")) {
                throw std::runtime_error("invalid/duplicate scenario or split");
            }
            std::vector<llama_token> tokens;
            if (chat) {
                common_chat_session session(templates.get(), llama_model_get_vocab(model), alc::reference_chat_inputs(c.at("chat")));
                tokens = common_chat_tokenize_prompt(llama_model_get_vocab(model), session.prompt());
            } else tokens = common_tokenize(ctx, text, true, false);
            if (tokens.empty() || tokens.size() > max_prompt_tokens || tokens.size() > llama_n_ctx(ctx)) {
                throw std::runtime_error("case exceeds registered prompt/context token budget");
            }
            if (preflight) {
                auto receipt = json({{"kind", "tokenization"}, {"scenario", scenario}, {"tokens", tokens.size()}});
                if (chat) {
                    const auto prepared = alc::reference_chat_inputs(c.at("chat"));
                    const auto raw = alc::reference_chat_inputs(c.at("chat"), false);
                    receipt["model_messages"] = json::array();
                    receipt["model_tools"] = json::array();
                    receipt["native_tool_count"] = prepared.tools.size();
                    for (const auto & message : prepared.messages) receipt["model_messages"].push_back({{"role", message.role}, {"content", message.content}});
                    for (const auto & tool : raw.tools) receipt["model_tools"].push_back({{"name", tool.name}, {"description", tool.description},
                        {"parameters", json::parse(tool.parameters)}, {"result_schema", tool.result_schema}});
                }
                output << receipt.dump() << '\n';
                continue;
            }
            llama_memory_clear(llama_get_memory(ctx), true);
            common_batch batch(ctx);
            size_t pos = 0;
            if (endpoint_only && tokens.size() > 1) {
                capture.active = false;
                for (; pos < tokens.size() - 1;) {
                    batch.clear();
                    const size_t end = std::min(tokens.size() - 1, pos + size_t(params.n_batch));
                    for (; pos < end; ++pos) batch.add(tokens[pos], llama_pos(pos), 0, false);
                    if (llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch.get())) throw std::runtime_error("prefix decode failed");
                }
                llama_synchronize(ctx);
                capture.active = true;
            }
            for (; pos < tokens.size(); ++pos) {
                batch.clear();
                batch.add(tokens[pos], llama_pos(pos), 0, true);
                capture.begin();
                if (llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch.get())) throw std::runtime_error("decode failed");
                llama_synchronize(ctx);
                if (!capture.error.empty()) throw std::runtime_error(capture.error);
                if (!disabled) {
                    for (int layer : capture.layers) {
                        if (!capture.attention_before.count(layer) || !capture.attention_after.count(layer) || !capture.ffn_after.count(layer)) {
                            throw std::runtime_error("missing capture boundary");
                        }
                        for (const std::string op : {"attention", "ffn"}) {
                            const auto & before = op == "attention" ? capture.attention_before.at(layer) : capture.attention_after.at(layer);
                            const auto & after = op == "attention" ? capture.attention_after.at(layer) : capture.ffn_after.at(layer);
                            auto row = observation(before, after);
                            row.update(json({{"kind", "observation"}, {"scenario", scenario}, {"split", split},
                                {"sequence", 0}, {"position", pos}, {"token", tokens[pos]}, {"layer", layer},
                                {"operation", op}, {"context", "exact teacher-forced prefix in scenario"}}));
                            if (endpoint_only) row["prefix_tokens"] = tokens;
                            output << row.dump() << '\n';
                        }
                    }
                }
                if (pos + 1 == tokens.size()) {
                    const auto * values = llama_get_logits_ith(ctx, -1);
                    if (!values) throw std::runtime_error("missing logits");
                    const int n = llama_vocab_n_tokens(llama_model_get_vocab(model));
                    std::vector<float> logits(values, values + n);
                    for (float value : logits) if (!std::isfinite(value)) throw std::runtime_error("non-finite logits");
                    json endpoint = {{"kind", "logits"}, {"scenario", scenario}, {"split", split},
                        {"position", pos}, {"values", logits}};
                    if (c.contains("choices_text")) {
                        endpoint["choice_tokens"] = json::array();
                        for (const auto & choice : c.at("choices_text")) {
                            const auto ids = common_tokenize(ctx, choice.get<std::string>(), false, false);
                            if (ids.size() != 1) throw std::runtime_error("answer choice must be a single token");
                            endpoint["choice_tokens"].push_back(ids.front());
                        }
                    }
                    output << endpoint.dump() << '\n';
                }
                if (!output) throw std::runtime_error("observation write failed");
            }
        }
        if (!count) throw std::runtime_error("no cases");
        const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        output << json({{"kind", "completion"}, {"scenarios", count}, {"copied_bytes", capture.bytes},
            {"tensor_get_seconds_excluding_scheduler_sync", capture.readback_seconds},
            {"elapsed_seconds_including_serialization", elapsed}}).dump() << '\n';
        output.close();
        if (!output) throw std::runtime_error("output flush failed");
        llama_perf_context_print(ctx);
        return 0;
    } catch (const std::exception & e) {
        std::cerr << "ALC observer: " << e.what() << '\n';
        return 1;
    }
}
