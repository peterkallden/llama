#pragma once

// Experimental C++ extension for model-neutral access to one logical KV cache position.
// Snapshots own cache-native bytes (including any applied RoPE/attention rotations); they
// are neither pre-RoPE activations nor a persistent serialization format.
// The model must outlive its snapshots. Callers exclusively own the context;
// synchronized access does not make concurrent decode safe. Capture follows a
// successful decode; recovery from a failed decode remains the caller's job. Unsupported memory
// types and shared/quantized storage fail closed. V0 requires sequence 0 in a
// single-sequence cache without pending shifts or copies. No experiment policy lives here.
#include "llama.h"
#include <memory>
#include <vector>

struct llama_kv_snapshot;
using llama_kv_snapshot_ptr = std::shared_ptr<const llama_kv_snapshot>;

enum class llama_kv_component : uint8_t { key = 1, value = 2, both = 3 };
enum class llama_kv_status { success, unsupported, invalid_selection, position_missing,
    shared_storage, unsupported_layout, incompatible_snapshot };

struct llama_kv_selection {
    uint32_t layer = 0; // Zero-based model layer, not the physical cache-layer index.
    llama_seq_id sequence = 0;
    llama_pos position = -1;
    llama_kv_component components = llama_kv_component::both;
};
struct llama_kv_metadata {
    llama_kv_selection selection;
    ggml_type key_type = GGML_TYPE_F32, value_type = GGML_TYPE_F32;
    uint32_t heads = 0; // KV heads (GQA), not query heads.
    uint32_t key_head_dim = 0, value_head_dim = 0;
    // Attention-cache rotation block sizes, not RoPE angles.
    uint32_t key_rotation = 0, value_rotation = 0;
};

// Capability includes current position/storage eligibility, not just cache type.
LLAMA_API llama_kv_status llama_kv_capability(llama_context * ctx, const llama_kv_selection & selection);
// Synchronizes before reading. On failure output is cleared; cache is unchanged.
LLAMA_API llama_kv_status llama_kv_capture(llama_context * ctx, const llama_kv_selection & selection, llama_kv_snapshot_ptr & output);
// Synchronizes and validates the entire request before any write. Restores only
// the requested captured components at the original logical layer/sequence/position.
// Requires the same live model instance and compatible context settings; other
// positions, metadata and unselected components are unchanged. CPU F16/F32 only.
// Current logits and already-computed later rows are not recomputed; the caller
// owns any required suffix replay.
LLAMA_API llama_kv_status llama_kv_restore(llama_context * ctx, const llama_kv_snapshot_ptr & snapshot, llama_kv_component components);
// Returns a copy of the native layout description; a null snapshot returns
// default metadata with position -1. It never exposes the owned byte buffers.
LLAMA_API llama_kv_metadata llama_kv_snapshot_metadata(const llama_kv_snapshot_ptr & snapshot);
// Diagnostic conversion of key OR value, not both. Output is cleared on an
// invalid request. Exact restore uses owned native bytes instead.
LLAMA_API llama_kv_status llama_kv_snapshot_values(const llama_kv_snapshot_ptr & snapshot, llama_kv_component component, std::vector<float> & output);
// Stable diagnostic spelling; does not allocate or inspect cache state.
LLAMA_API const char * llama_kv_status_name(llama_kv_status status);
