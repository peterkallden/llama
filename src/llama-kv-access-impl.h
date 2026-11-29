#pragma once
// Private snapshot representation shared only by the facade and cache adapter.
// Never retain physical cells or borrowed tensor/context pointers in a snapshot.
#include "llama-kv-access.h"
#include <array>
struct llama_model;
struct llama_kv_snapshot {
    llama_kv_metadata metadata;
    const llama_model * model = nullptr; // Identity only; model outlives snapshot.
    std::vector<uint8_t> key, value;
    std::array<double, 9> context_signature{};
};
