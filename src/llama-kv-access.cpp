#include "llama-kv-access-impl.h"
#include "llama-context.h"
#include "llama-kv-access-internal.h"
#include <cstring>

static std::array<double, 9> signature(llama_context * ctx) {
    const auto & c = ctx->get_cparams();
    return {{double(c.rope_scaling_type),c.rope_freq_base,c.rope_freq_scale,
        double(c.n_ctx_orig_yarn),c.yarn_ext_factor,c.yarn_attn_factor,c.yarn_beta_fast,c.yarn_beta_slow,double(c.n_ctx_seq)}};
}
llama_kv_status llama_kv_capture(llama_context * ctx, const llama_kv_selection & selection, llama_kv_snapshot_ptr & output) {
    output.reset();
    if (!ctx) return llama_kv_status::invalid_selection;
    ctx->synchronize();
    if (ctx->get_cparams().ctx_type != LLAMA_CONTEXT_TYPE_DEFAULT) return llama_kv_status::unsupported;
    auto * memory = ctx->get_memory();
    auto * access = memory ? memory->kv_access() : nullptr;
    if (!access) return llama_kv_status::unsupported;
    llama_kv_snapshot_ptr captured;
    auto status = access->kv_capture(selection,captured);
    if (status == llama_kv_status::success) {
        auto owned = std::make_shared<llama_kv_snapshot>(*captured);
        owned->context_signature = signature(ctx);
        output = std::move(owned);
    }
    return status;
}
llama_kv_status llama_kv_capability(llama_context * ctx, const llama_kv_selection & selection) {
    llama_kv_snapshot_ptr unused;
    return llama_kv_capture(ctx,selection,unused);
}
llama_kv_status llama_kv_restore(llama_context * ctx, const llama_kv_snapshot_ptr & snapshot, llama_kv_component components) {
    if (!ctx || !snapshot) return llama_kv_status::invalid_selection;
    ctx->synchronize();
    if (ctx->get_cparams().ctx_type != LLAMA_CONTEXT_TYPE_DEFAULT) return llama_kv_status::unsupported;
    if (snapshot->model != &ctx->get_model() || snapshot->context_signature != signature(ctx))
        return llama_kv_status::incompatible_snapshot;
    auto * memory = ctx->get_memory();
    auto * access = memory ? memory->kv_access() : nullptr;
    return access ? access->kv_restore(*snapshot,components) : llama_kv_status::unsupported;
}
llama_kv_metadata llama_kv_snapshot_metadata(const llama_kv_snapshot_ptr & snapshot) {
    return snapshot ? snapshot->metadata : llama_kv_metadata{};
}
llama_kv_status llama_kv_snapshot_values(const llama_kv_snapshot_ptr & snapshot, llama_kv_component component, std::vector<float> & output) {
    output.clear();
    if (!snapshot || (component != llama_kv_component::key && component != llama_kv_component::value))
        return llama_kv_status::invalid_selection;
    const bool key = component == llama_kv_component::key;
    const auto & bytes = key ? snapshot->key : snapshot->value;
    if (bytes.empty()) return llama_kv_status::invalid_selection;
    const auto type = key ? snapshot->metadata.key_type : snapshot->metadata.value_type;
    if (type != GGML_TYPE_F32 && type != GGML_TYPE_F16) return llama_kv_status::unsupported_layout;
    const size_t size = type == GGML_TYPE_F32 ? sizeof(float) : sizeof(ggml_fp16_t);
    if (bytes.size()%size) return llama_kv_status::incompatible_snapshot;
    output.resize(bytes.size()/size);
    for (size_t i=0;i<output.size();++i) {
        if (type == GGML_TYPE_F32) std::memcpy(&output[i],bytes.data()+i*size,size);
        else { ggml_fp16_t value; std::memcpy(&value,bytes.data()+i*size,size); output[i]=ggml_fp16_to_fp32(value); }
    }
    return llama_kv_status::success;
}
const char * llama_kv_status_name(llama_kv_status status) {
    switch (status) {
        case llama_kv_status::success:return "success";
        case llama_kv_status::unsupported:return "unsupported";
        case llama_kv_status::invalid_selection:return "invalid_selection";
        case llama_kv_status::position_missing:return "position_missing";
        case llama_kv_status::shared_storage:return "shared_storage";
        case llama_kv_status::unsupported_layout:return "unsupported_layout";
        case llama_kv_status::incompatible_snapshot:return "incompatible_snapshot";
    }
    return "unknown";
}
