#include "../../../tools/agent/runtime/agent-alc-adapter.h"
#include "ggml-cpu.h"
#include "hash/hash.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

#define CHECK(x) do { if (!(x)) throw std::runtime_error("check failed at line " + std::to_string(__LINE__)); } while (false)
int main() {
    const auto folder = std::filesystem::temp_directory_path() /
        ("alc-runtime-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directory(folder);
    try {
        const auto model = folder / "model";
        { std::ofstream out(model); out << "reference"; }
        nlohmann::json doc = {{"schema", "alc-runtime.v1"}, {"version", "v00000001"}, {"rank", 1},
            {"binding", {{"architecture", "qwen2"}, {"operation", "ffn_residual"}, {"width", 2}, {"layer", 0},
                {"model_sha256", hash_sha256_hex("reference", 9)}}},
            {"parameters", {{"input_mean", {1, -1}}, {"input_scale", {2}}, {"encoder", {2, 3}},
                {"encoder_bias", {0.5}}, {"decoder", {4, -2}}, {"target_mean", {10, 20}}}}};
        const auto artifact = folder / "artifact.json";
        auto save = [&]() { const auto text = doc.dump(); std::ofstream out(artifact); out << text;
            return hash_sha256_hex(text.data(), text.size()); };
        const auto sha = save();
        auto adapter = common_agent_alc_adapter::load(artifact.string(), sha, model.string());
        CHECK(adapter->version() == "v00000001");
        ggml_context_ptr ctx(ggml_init({1024 * 1024, nullptr, false}));
        auto * input = ggml_new_tensor_2d(ctx.get(), GGML_TYPE_F32, 2, 2);
        const float values[] = {3, 1, 1, -1};
        std::copy(values, values + 4, static_cast<float *>(input->data));
        auto * output = adapter->predictor().apply(ctx.get(), input);
        auto * graph = ggml_new_graph(ctx.get());
        ggml_build_forward_expand(graph, output);
        CHECK(ggml_graph_compute_with_ctx(ctx.get(), graph, 2) == GGML_STATUS_SUCCESS);
        const float expected[] = {32, 9, 12, 19};
        for (int i = 0; i < 4; ++i) CHECK(std::abs(static_cast<float *>(output->data)[i] - expected[i]) < 1e-5);
        auto rejects = [&](const std::string & digest) {
            try { common_agent_alc_adapter::load(artifact.string(), digest, model.string()); }
            catch (const std::exception &) { return true; }
            return false;
        };
        CHECK(rejects(std::string(64, 'a')));
        doc["rank"] = 1.5; CHECK(rejects(save())); doc["rank"] = 1;
        doc["parameters"]["input_scale"] = {0}; CHECK(rejects(save()));
        doc["parameters"]["input_scale"] = {2}; doc["parameters"]["encoder"] = {1}; CHECK(rejects(save()));
        doc["parameters"]["encoder"] = {2, 3}; doc["binding"]["model_sha256"] = std::string(64, '0'); CHECK(rejects(save()));
        doc["binding"]["architecture"] = "phi3"; CHECK(rejects(save()));
        std::filesystem::remove_all(folder);
        std::cout << "runtime math, batched columns, immutable identity and invalid bindings passed\n";
        return 0;
    } catch (const std::exception & e) {
        std::cerr << e.what() << '\n';
        std::filesystem::remove_all(folder);
        return 1;
    }
}
