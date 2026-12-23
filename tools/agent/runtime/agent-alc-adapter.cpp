#include "agent-alc-adapter.h"
#include "../../../src/llama-ext.h"
#include "ggml-backend.h"
#include "ggml-cpu.h"
#include "hash/hash.h"
#include <nlohmann/json.hpp>
extern "C" {
#include "../../../vendor/hash/sha256/sha256.h"
}
#include <array>
#include <cmath>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
constexpr size_t max_artifact_bytes = 64 * 1024 * 1024;
void require(bool ok, const char * message) {
    if (!ok) throw std::runtime_error(std::string("ALC: ") + message);
}
bool digest_string(const std::string & value) {
    return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == std::string::npos;
}
std::vector<float> array(const nlohmann::json & value, size_t count) {
    require(value.is_array() && value.size() == count, "invalid parameter dimensions");
    auto result = value.get<std::vector<float>>();
    for (float v : result) require(std::isfinite(v), "non-finite parameter");
    return result;
}
}

std::unique_ptr<common_agent_alc_adapter> common_agent_alc_adapter::load(
        const std::string & path, const std::string & expected_sha256,
        const std::string & model_path) {
    require(digest_string(expected_sha256), "artifact_sha256 must be a lowercase SHA-256 digest");
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    require(bool(input), "cannot open runtime artifact");
    auto size = input.tellg();
    require(size > 0 && uint64_t(size) <= max_artifact_bytes, "runtime artifact exceeds 64 MiB limit");
    std::string bytes(size_t(size), '\0');
    input.seekg(0);
    input.read(&bytes[0], size);
    require(bool(input), "runtime artifact read failed");
    require(hash_sha256_hex(bytes.data(), bytes.size()) == expected_sha256, "runtime artifact digest mismatch");
    const auto doc = nlohmann::json::parse(bytes);
    require(doc.at("schema") == "alc-runtime.v1", "unsupported runtime artifact schema");
    const auto & binding = doc.at("binding");
    require(binding.at("architecture") == "qwen2" && binding.at("operation") == "ffn_residual",
        "only Qwen2 FFN residual predictors are supported");
    const auto model_sha = binding.at("model_sha256").get<std::string>();
    require(digest_string(model_sha), "invalid reference model digest");
    require(binding.at("width").is_number_integer() && binding.at("layer").is_number_integer() &&
        doc.at("rank").is_number_integer(), "predictor dimensions must be integers");
    const int64_t width = binding.at("width").get<int64_t>();
    const int64_t rank = doc.at("rank").get<int64_t>();
    const int64_t layer = binding.at("layer").get<int64_t>();
    require(width > 0 && width <= 16384 && rank > 0 && rank <= width && layer >= 0 && layer < 1024,
        "invalid predictor dimensions or layer");
    require(uint64_t(width) * rank <= 4 * 1024 * 1024, "predictor exceeds parameter budget");
    const auto & p = doc.at("parameters");
    const auto mean = array(p.at("input_mean"), size_t(width));
    const auto scale = array(p.at("input_scale"), 1);
    require(scale[0] > 0, "input_scale must be positive");
    const auto encoder = array(p.at("encoder"), size_t(width * rank));
    const auto bias = array(p.at("encoder_bias"), size_t(rank));
    const auto decoder = array(p.at("decoder"), size_t(rank * width));
    const auto target = array(p.at("target_mean"), size_t(width));
    const auto version = doc.at("version").get<std::string>();
    require(version.size() == 9 && version[0] == 'v' &&
        version.find_first_not_of("0123456789", 1) == std::string::npos, "invalid version identity");
    require(hash_sha256_file(model_path) == model_sha, "reference model digest mismatch");

    auto result = std::unique_ptr<common_agent_alc_adapter>(new common_agent_alc_adapter);
    result->version_ = version;
    result->width_ = int32_t(width);
    result->predictor_.layer = uint32_t(layer);
    result->context_.reset(ggml_init({6 * ggml_tensor_overhead(), nullptr, true}));
    require(bool(result->context_), "tensor context allocation failed");
    auto & ref = result->predictor_;
    auto * ctx = result->context_.get();
    ref.input_mean = ggml_new_tensor_1d(ctx, GGML_TYPE_F32, width);
    ref.input_scale = ggml_new_tensor_1d(ctx, GGML_TYPE_F32, 1);
    ref.encoder = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, width, rank);
    ref.encoder_bias = ggml_new_tensor_1d(ctx, GGML_TYPE_F32, rank);
    ref.decoder = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, rank, width);
    ref.target_mean = ggml_new_tensor_1d(ctx, GGML_TYPE_F32, width);
    result->buffer_.reset(ggml_backend_alloc_ctx_tensors_from_buft(ctx, ggml_backend_cpu_buffer_type()));
    require(bool(result->buffer_), "parameter buffer allocation failed");
    ggml_backend_buffer_set_usage(result->buffer_.get(), GGML_BACKEND_BUFFER_USAGE_WEIGHTS);
    const auto set = [](ggml_tensor * tensor, const std::vector<float> & values) {
        ggml_backend_tensor_set(tensor, values.data(), 0, values.size() * sizeof(float));
    };
    set(ref.input_mean, mean); set(ref.input_scale, scale);
    set(ref.encoder, encoder); set(ref.encoder_bias, bias);
    set(ref.decoder, decoder); set(ref.target_mean, target);
    return result;
}

void common_agent_alc_adapter::bind(llama_context * context) const {
    const auto * model = llama_get_model(context);
    char architecture[64] = {};
    llama_model_meta_val_str(model, "general.architecture", architecture, sizeof(architecture));
    require(std::string(architecture) == "qwen2", "loaded model architecture mismatch");
    require(llama_model_n_embd(model) == width_ && predictor_.layer < uint32_t(llama_model_n_layer(model)),
        "loaded model width or layer mismatch");
    llama_set_ffn_predictor(context, &predictor_);
}
