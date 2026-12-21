#include "arg.h"
#include "common.h"
#include "llama.h"
#include "llama-adapter.h"
#include "llama-model.h"
#include "llama-ext.h"
#include "functional-metrics.h"
#include "functional-calibration.h"
#include "native/replay-session.h"
#include "native/reference-input.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <fstream>
#include <iostream>
#include <map>
#include <set>

using json = nlohmann::ordered_json;

static json metrics_json(const alc::distribution_metrics & m) {
    return {{"logit_max_abs", m.max_abs}, {"logit_rmse", m.rmse}, {"kl_reference_to_candidate", m.kl},
        {"top1_agreement", m.top1_agreement}, {"top10_overlap", m.top10_overlap},
        {"reference_top1", m.reference_top1}, {"candidate_top1", m.candidate_top1},
        {"reference_choice", m.reference_choice}, {"candidate_choice", m.candidate_choice},
        {"candidate_choice_probability_mass", m.candidate_choice_mass}};
}

int main(int argc, char ** argv) {
    try {
        std::string input_path, output_path;
        std::vector<char *> args{argv[0]};
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--alc-probes" || arg == "--alc-output") {
                if (++i == argc) throw std::runtime_error("missing functional argument");
                (arg == "--alc-probes" ? input_path : output_path) = argv[i];
            } else args.push_back(argv[i]);
        }
        if (input_path.empty() || output_path.empty()) throw std::runtime_error("requires --alc-probes and --alc-output");
        std::ifstream input(input_path);
        std::string line;
        if (!input || !std::getline(input, line) || line.size() > 16384) throw std::runtime_error("invalid probe manifest");
        const auto manifest = json::parse(line);
        const int horizon = manifest.at("horizon").get<int>();
        const std::string prefix_replay = manifest.value("prefix_replay", std::string("rebuild"));
        if (manifest.at("schema") != "alc-functional-probes.v1" || horizon < 0 || horizon > 3 ||
                (prefix_replay != "rebuild" && prefix_replay != "state_seq") ||
                manifest.at("scenarios").get<int>() < 1 || manifest.at("scenarios").get<int>() > 32) {
            throw std::runtime_error("unsupported functional probe contract");
        }
        if (manifest.value("export_difference_diagnostics", false) && !manifest.value("export_sensitivity_metric", false)) {
            throw std::runtime_error("difference diagnostics require sensitivity export");
        }
        const bool profile_export = manifest.value("measure_response_profile", false);
        if (profile_export && (prefix_replay != "state_seq" || manifest.value("export_sensitivity_metric", false) ||
                manifest.at("profile_max_evaluations").get<size_t>() > 66)) {
            throw std::runtime_error("response profiles require bounded checkpoint replay without duplicate metric export");
        }
        const int profile_horizon = manifest.value("profile_horizon", 0);
        if (profile_horizon < 0 || profile_horizon > horizon || (profile_horizon && !profile_export)) {
            throw std::runtime_error("invalid response profile horizon");
        }
        const bool chat = manifest.value("chat", false);
        const int maximum = manifest.value("max_prompt_tokens", 64);
        const int prefill_batch = manifest.value("prefill_batch", 1);
        const int response_tokens = manifest.value("response_tokens", 0);
        if (maximum < 1 || maximum > 4096 || prefill_batch < 1 || prefill_batch > 128 ||
                response_tokens < 0 || response_tokens > 256 || (prefill_batch > 1 && prefix_replay != "state_seq")) {
            throw std::runtime_error("invalid full-context probe budget");
        }
        common_init();
        common_params params;
        if (!common_params_parse(int(args.size()), args.data(), params, LLAMA_EXAMPLE_COMMON)) return 1;
        if (!params.lora_adapters.empty() || !params.control_vectors.empty() || params.model.path != manifest.at("model_path")) {
            throw std::runtime_error("functional model binding or reference configuration mismatch");
        }
        params.n_batch = params.n_ubatch = prefill_batch;
        params.warmup = false;
        llama_backend_init();
        auto init = common_init_from_params(params);
        auto * model = init->model();
        auto * ctx = init->context();
        if (!model || !ctx) throw std::runtime_error("functional model initialization failed");
        char architecture[64];
        const int arch_size = llama_model_meta_val_str(model, "general.architecture", architecture, sizeof(architecture));
        if (arch_size < 0 || size_t(arch_size) >= sizeof(architecture) ||
                (std::string(architecture) != "qwen2" && std::string(architecture) != "qwen3") ||
                manifest.at("architecture") != architecture) throw std::runtime_error("unsupported functional architecture");
        const int width = llama_model_n_embd(model), depth = llama_model_n_layer(model);
        const int layer = manifest.at("patch_layer").get<int>();
        if (width <= 0 || width > 65536 || width != manifest.at("width") || layer < 1 || layer >= depth - 1 ||
                !llama_memory_supports_rewind_last(llama_get_memory(ctx))) {
            throw std::runtime_error("unsupported functional dimensions or replay memory");
        }
        auto templates = chat ? common_chat_templates_init(model, "") : common_chat_templates_ptr{};
        llama_set_embeddings_layer_inp(ctx, uint32_t(layer), true);
        std::vector<std::string> layer_devices;
        for (int i = 0; i < depth; ++i) {
            const auto dev = model->dev_layer(i);
            layer_devices.push_back(dev ? ggml_backend_dev_name(dev) : "none");
        }
        std::ofstream output(output_path);
        if (!output) throw std::runtime_error("cannot open functional output");
        output << json({{"kind", "manifest"}, {"schema", "alc-functional-results.v1"},
            {"probe_manifest", manifest}, {"execution", "shadow replacement after full FFN"},
            {"continuation", "reference-greedy forced tokens; count in probe manifest"},
            {"completion_sampling", "greedy with per-case recorded grammar"},
            {"cache_type_k", ggml_type_name(params.cache_type_k)}, {"cache_type_v", ggml_type_name(params.cache_type_v)},
            {"layer_devices", layer_devices}, {"effective_n_gpu_layers", model->n_gpu_layers()},
            {"production_eligible", false}}).dump() << '\n';
        std::set<std::string> scenarios;
        const auto start = std::chrono::steady_clock::now();
        while (std::getline(input, line)) {
            if (line.size() > 4U * 1024U * 1024U || scenarios.size() >= 32) throw std::runtime_error("functional input budget exceeded");
            const auto probe = json::parse(line);
            const auto scenario = probe.at("scenario").get<std::string>();
            if (scenario.empty() || scenario.size() > 256 || !scenarios.insert(scenario).second) throw std::runtime_error("invalid probe scenario");
            std::vector<llama_token> tokens;
            if (chat) {
                common_chat_session conversation(templates.get(), llama_model_get_vocab(model), alc::reference_chat_inputs(probe.at("chat")));
                tokens = common_chat_tokenize_prompt(llama_model_get_vocab(model), conversation.prompt());
            } else tokens = common_tokenize(ctx, probe.at("text").get<std::string>(), true, false);
            if (tokens.empty() || tokens.size() > size_t(maximum) || tokens.size() + std::max(horizon, response_tokens) > llama_n_ctx(ctx) ||
                    tokens != probe.at("tokens").get<std::vector<llama_token>>()) throw std::runtime_error("functional prefix token mismatch");
            const auto choices = probe.at("choice_tokens").get<std::vector<int>>();
            if (choices.size() != 2 && !(choices.empty() && manifest.value("unlabeled", false))) throw std::runtime_error("requires two answer choices");
            for (size_t i = 0; i < choices.size(); ++i) {
                const auto ids = common_tokenize(ctx, probe.at("choices_text").at(i).get<std::string>(), false, false);
                if (ids.size() != 1 || ids.front() != choices[i]) throw std::runtime_error("functional answer token mismatch");
            }
            const int position = int(tokens.size() - 1);
            alc::replay_session session(ctx, layer, tokens, size_t(prefill_batch));
            session.prepare_reference(horizon, prefix_replay == "state_seq");
            const auto & reference = session.reference();
            const auto & continuation = session.continuation();
            output << json({{"kind", "replay_check"}, {"scenario", scenario},
                {"logit_max_abs", alc::compare_logits(session.original(), reference.front()).max_abs}}).dump() << '\n';
            if (prefix_replay == "state_seq") {
                output << json({{"kind", "checkpoint_check"}, {"scenario", scenario}, {"bytes", session.checkpoint_bytes()},
                    {"prefix_positions", position}, {"logit_max_abs", alc::compare_logits(reference.front(), session.checkpoint_replay_logits()).max_abs}}).dump() << '\n';
            }
            if (manifest.value("export_reference_logits", false)) {
                output << json({{"kind", "reference_logits"}, {"scenario", scenario}, {"values", reference.front()}}).dump() << '\n';
            }
            // Greedy completions use each arm's own tokens after one prompt-boundary intervention.
            // They are separate from the reference-forced KL trajectory above.
            auto generate = [&]() {
                std::vector<llama_token> generated;
                std::string text, stop = "length";
                const std::string recorded_grammar=chat?probe.at("chat").value("grammar",std::string{}):std::string{};
                std::unique_ptr<llama_sampler,decltype(&llama_sampler_free)> grammar(
                    recorded_grammar.empty()?nullptr:llama_sampler_init_grammar(llama_model_get_vocab(model),recorded_grammar.c_str(),"root"),
                    llama_sampler_free);
                if(!recorded_grammar.empty() && !grammar)throw std::runtime_error("recorded completion grammar is invalid");
                for (int step = 0; step < response_tokens; ++step) {
                    auto token = llama_token(alc::top_indices(session.logits(), 1).front());
                    if(grammar) {
                        const auto & values=session.logits();std::vector<llama_token_data> choices(values.size());
                        for(size_t i=0;i<values.size();++i)choices[i]={llama_token(i),values[i],0.0f};
                        llama_token_data_array candidates{choices.data(),choices.size(),-1,false};
                        llama_sampler_apply(grammar.get(),&candidates);
                        const auto best=std::max_element(candidates.data,candidates.data+candidates.size,[](const auto & a,const auto & b){return a.logit<b.logit;});
                        if(best==candidates.data+candidates.size || !std::isfinite(best->logit))throw std::runtime_error("recorded grammar has no valid next token");
                        token=best->id;llama_sampler_accept(grammar.get(),token);
                    }
                    generated.push_back(token);
                    if (llama_vocab_is_eog(llama_model_get_vocab(model), token)) { stop = "eog"; break; }
                    text += common_token_to_piece(ctx, token, true);
                    if (step + 1 < response_tokens) session.decode(token, position + step + 1);
                }
                auto response = json({{"tokens", generated}, {"text", text}, {"stop", stop}, {"recorded_grammar_applied",bool(grammar)}});
                if (chat && (probe.at("chat").value("tool_output_format", std::string{}) == "dsl" ||
                        probe.at("chat").value("tool_output_format", std::string{}) == "compact_dsl")) {
                    const auto raw = alc::reference_chat_inputs(probe.at("chat"), false);
                    if (!raw.tools.empty()) {
                        common_agent_tool_call call;
                        std::string error;
                        const bool valid = common_parse_model_tool_call(common_agent_tool_output_format::compact_dsl, text, raw.tools, call, error);
                        response["tool_parse_valid"] = valid;
                        response["tool_parse_error"] = error;
                        if (valid) response["tool_call"] = {{"name", call.name}, {"arguments", json::parse(call.arguments_json)}};
                    }
                }
                return response;
            };
            json original_response;
            if (response_tokens) {
                session.restore_reference();
                if (session.logits() != reference.front()) throw std::runtime_error("response reference replay differs");
                original_response = generate();
                original_response.update(json({{"kind", "response"}, {"scenario", scenario}, {"split", probe.at("split")}, {"arm", "original"}}));
                output << original_response.dump(-1, ' ', false, json::error_handler_t::replace) << '\n';
            }
            const auto expected_input = probe.at("reference_after").get<std::vector<float>>();
            if (expected_input.size() != size_t(width)) throw std::runtime_error("functional reference input dimension mismatch");
            const bool metric_export = manifest.value("export_sensitivity_metric", false);
            std::map<std::string, std::vector<std::vector<float>>> endpoints;
            std::map<std::string, std::vector<float>> patches;
            std::set<std::string> names;
            const auto & arms = probe.at("arms");
            if (arms.empty() || arms.size() > 12) throw std::runtime_error("functional arm budget exceeded");
            for (const auto & arm : arms) {
                const auto name = arm.at("name").get<std::string>();
                if (name.empty() || name.size() > 64 || !names.insert(name).second) throw std::runtime_error("invalid arm name");
                const auto values = arm.at("values").get<std::vector<float>>();
                if (values.size() != size_t(width)) throw std::runtime_error("functional patch dimension mismatch");
                for (float value : values) if (!std::isfinite(value)) throw std::runtime_error("non-finite functional patch");
                if (metric_export || profile_export) patches[name] = values;
                session.apply_patch(values, expected_input);
                for (int step = 0; step <= horizon; ++step) {
                    auto current = session.logits();
                    if (name == "identity") alc::require_replay_match(reference[step], current);
                    if (step == 0 || metric_export || (profile_export && step <= profile_horizon)) endpoints[name].push_back(current);
                    auto row = metrics_json(alc::compare_logits(reference[step], current, choices));
                    row.update(json({{"kind", "comparison"}, {"scenario", scenario}, {"split", probe.at("split")},
                        {"arm", name}, {"step", step}, {"patch_applied", true}}));
                    output << row.dump() << '\n';
                    if (step < horizon) session.decode(continuation[step], position + step + 1);
                }
            }
            if (response_tokens) {
                for (const auto & arm : arms) {
                    const auto name = arm.at("name").get<std::string>();
                    session.apply_patch(arm.at("values").get<std::vector<float>>(), expected_input);
                    auto response = generate();
                    if (name == "identity" && response.at("tokens") != original_response.at("tokens")) {
                        throw std::runtime_error("identity free response differs from original");
                    }
                    response.update(json({{"kind", "response"}, {"scenario", scenario}, {"split", probe.at("split")}, {"arm", name}}));
                    output << response.dump(-1, ' ', false, json::error_handler_t::replace) << '\n';
                }
            }
            if (!names.count("identity")) throw std::runtime_error("identity arm required");
            if (profile_export) {
                const auto & definition = probe.at("response_profile");
                const auto & raw_basis = definition.at("basis");
                if (!raw_basis.is_array() || raw_basis.empty() || raw_basis.size() > 32) throw std::runtime_error("invalid response basis budget");
                if (raw_basis.size() != manifest.at("profile_rank").get<size_t>() || definition.at("key") != manifest.at("profile_key")) {
                    throw std::runtime_error("response profile protocol mismatch");
                }
                for (const auto & v : raw_basis) if (!v.is_array() || v.size() != size_t(width)) throw std::runtime_error("response basis width mismatch");
                const auto basis = raw_basis.get<std::vector<std::vector<double>>>();
                alc::measurement_config config;
                config.scales = manifest.at("profile_scales").get<std::vector<double>>();
                config.max_evaluations = manifest.at("profile_max_evaluations").get<size_t>();
                size_t evaluations = 0;
                auto runner = [&](const std::vector<float> & values) {
                    session.apply_patch(values, expected_input);
                    std::vector<std::vector<float>> frames;
                    for (int step = 0; step <= profile_horizon; ++step) {
                        frames.push_back(session.logits());
                        if (values == expected_input && frames.back() != reference[step]) throw std::runtime_error("response identity differs from original reference");
                        if (step < profile_horizon) session.decode(continuation[step], position + step + 1);
                    }
                    ++evaluations;
                    return frames;
                };
                const auto profiles = alc::measure_profiles(runner, size_t(profile_horizon + 1), definition.at("key").get<std::string>(), expected_input, basis, config);
                for (int step = 0; step <= profile_horizon; ++step) {
                const auto & profile = profiles[step];
                json curves = json::array(), observations = json::array();
                for (const auto & curve : profile.curves) curves.push_back({{"amplitudes", curve.amplitudes},
                    {"positive_kl", curve.positive_kl}, {"negative_kl", curve.negative_kl}});
                for (const auto & name : names) {
                    if (name == "identity") continue;
                    std::vector<double> error(width);
                    for (int k = 0; k < width; ++k) error[k] = double(patches.at(name)[k]) - expected_input[k];
                    const auto projection = alc::project_error(basis, error);
                    observations.push_back({{"name", name}, {"coefficients", projection.coefficients},
                        {"outside_squared", projection.outside_squared},
                        {"actual_kl", alc::compare_logits(reference[step], endpoints.at(name).at(step)).kl}});
                }
                auto record = json({{"kind", step == 0 ? "response_profile" : "trajectory_response_profile"}, {"scenario", scenario}, {"split", probe.at("split")},
                    {"profile", {{"key", profile.key}, {"state_norm", profile.state_norm}, {"curves", curves}}},
                    {"errors", observations}, {"evaluations", evaluations}, {"identity_logit_max_abs", 0}});
                if (step) record["step"] = step;
                output << record.dump() << '\n';
                }
            }
            const auto & pairs = probe.at("sensitivity_pairs");
            if (pairs.size() > 5 || (metric_export && pairs.empty())) throw std::runtime_error("invalid sensitivity pair budget");
            std::vector<std::string> direction_names;
            std::vector<std::vector<double>> input_directions;
            for (const auto & pair : probe.at("sensitivity_pairs")) {
                const double epsilon = pair.at("epsilon").get<double>();
                if (!std::isfinite(epsilon) || epsilon <= 0) throw std::runtime_error("invalid sensitivity radius");
                const auto plus_name = pair.at("plus").get<std::string>(), minus_name = pair.at("minus").get<std::string>();
                if (plus_name == minus_name) throw std::runtime_error("identical sensitivity arms");
                const auto & plus = endpoints.at(plus_name).front();
                const auto & minus = endpoints.at(minus_name).front();
                double squared = 0;
                for (size_t i = 0; i < plus.size(); ++i) squared += std::pow(double(plus[i]) - minus[i], 2);
                auto row = json({{"kind", "directional_sensitivity"}, {"scenario", scenario}, {"split", probe.at("split")},
                    {"epsilon", epsilon}, {"logit_l2_derivative", std::sqrt(squared) / (2 * epsilon)}});
                if (metric_export) {
                    const auto name = pair.at("direction").get<std::string>();
                    if (name.empty() || name.size() > 64 || std::find(direction_names.begin(), direction_names.end(), name) != direction_names.end()) {
                        throw std::runtime_error("invalid sensitivity direction identity");
                    }
                    direction_names.push_back(name);
                    const auto & pv = patches.at(plus_name), & mv = patches.at(minus_name);
                    std::vector<double> direction(width);
                    double centered_error = 0, displacement = 0;
                    for (int k = 0; k < width; ++k) {
                        direction[k] = (double(pv[k]) - mv[k]) / (2 * epsilon);
                        const double error = (double(pv[k]) + mv[k]) / 2 - expected_input[k];
                        centered_error += error * error;
                        displacement += std::pow((double(pv[k]) - mv[k]) / 2, 2);
                    }
                    if (displacement <= 0 || centered_error > 1e-6 * displacement) throw std::runtime_error("asymmetric applied sensitivity probes");
                    input_directions.push_back(std::move(direction));
                    row["direction"] = name;
                    row["center_error_relative"] = std::sqrt(centered_error / displacement);
                }
                output << row.dump() << '\n';
            }
            if (metric_export) {
                std::vector<std::vector<double>> input_gram(pairs.size(), std::vector<double>(pairs.size()));
                for (size_t i = 0; i < pairs.size(); ++i) for (size_t j = 0; j < pairs.size(); ++j) {
                    for (int k = 0; k < width; ++k) input_gram[i][j] += input_directions[i][k] * input_directions[j][k];
                }
                for (int step = 0; step <= horizon; ++step) {
                    std::vector<std::vector<double>> derivatives;
                    for (const auto & pair : pairs) {
                        const auto & plus = endpoints.at(pair.at("plus").get<std::string>()).at(step);
                        const auto & minus = endpoints.at(pair.at("minus").get<std::string>()).at(step);
                        const double epsilon = pair.at("epsilon").get<double>();
                        std::vector<double> derivative(plus.size());
                        for (size_t k = 0; k < plus.size(); ++k) derivative[k] = (double(plus[k]) - minus[k]) / (2 * epsilon);
                        derivatives.push_back(std::move(derivative));
                    }
                    output << json({{"kind", "sensitivity_metric"}, {"scenario", scenario}, {"split", probe.at("split")},
                        {"step", step}, {"directions", direction_names}, {"input_gram", input_gram},
                        {"fisher_gram", alc::distribution_gram(reference[step], derivatives, true)},
                        {"logit_gram", alc::distribution_gram(reference[step], derivatives, false)}}).dump() << '\n';
                    if (manifest.value("export_difference_diagnostics", false)) {
                        for (const auto & pair : pairs) {
                            const auto & plus = endpoints.at(pair.at("plus").get<std::string>()).at(step);
                            const auto & minus = endpoints.at(pair.at("minus").get<std::string>()).at(step);
                            const double epsilon = pair.at("epsilon").get<double>();
                            std::vector<std::vector<double>> differences(3, std::vector<double>(plus.size()));
                            for (size_t k = 0; k < plus.size(); ++k) {
                                differences[0][k] = (double(plus[k]) - minus[k]) / (2 * epsilon);
                                differences[1][k] = (double(plus[k]) - reference[step][k]) / epsilon;
                                differences[2][k] = (double(reference[step][k]) - minus[k]) / epsilon;
                            }
                            output << json({{"kind", "difference_diagnostics"}, {"scenario", scenario}, {"step", step},
                                {"direction", pair.at("direction")}, {"epsilon", epsilon},
                                {"order", {"central", "forward", "backward"}},
                                {"fisher_gram", alc::distribution_gram(reference[step], differences, true)},
                                {"logit_gram", alc::distribution_gram(reference[step], differences, false)}}).dump() << '\n';
                        }
                    }
                }
            }
            output.flush();
            if (!output) throw std::runtime_error("functional scenario write failed");
        }
        if (scenarios.size() != manifest.at("scenarios")) throw std::runtime_error("incomplete functional input");
        output << json({{"kind", "completion"}, {"scenarios", scenarios.size()},
            {"elapsed_seconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count()}}).dump() << '\n';
        output.close();
        if (!output) throw std::runtime_error("functional output write failed");
        return 0;
    } catch (const std::exception & e) {
        std::cerr << "ALC functional: " << e.what() << '\n';
        return 1;
    }
}
