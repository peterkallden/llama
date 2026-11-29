#pragma once
// Optional internal memory adapter; the context facade owns synchronization.
#include "llama-kv-access.h"

// Internal optional memory capability. Direct callers must ensure synchronization
// and exclusive ownership; external clients use the context facade above.
struct llama_kv_access_i {
    virtual ~llama_kv_access_i() = default;
    virtual llama_kv_status kv_capture(const llama_kv_selection &, llama_kv_snapshot_ptr &) const = 0;
    virtual llama_kv_status kv_restore(const llama_kv_snapshot &, llama_kv_component) = 0;
};
