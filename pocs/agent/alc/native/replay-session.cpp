#include "replay-session.h"
#include "llama-ext.h"
#include "llama-adapter.h"
#include "functional-metrics.h"
#include <stdexcept>
#include <utility>

namespace alc {
namespace {
struct patch_scope {
    llama_context * ctx;
    patch_scope(llama_context * ctx, const llama_residual_patch_ref * ref) : ctx(ctx) { llama_set_residual_patch(ctx, ref); }
    ~patch_scope() { llama_set_residual_patch(ctx, nullptr); }
};
}

replay_session::replay_session(llama_context * ctx, int layer, std::vector<llama_token> tokens, size_t prefill_batch) :
    ctx_(ctx), layer_(layer), prefill_batch_(prefill_batch), tokens_(std::move(tokens)), batch_(ctx) {
    if (!prefill_batch || prefill_batch > 128) throw std::invalid_argument("invalid replay prefill batch");
}

replay_session::~replay_session() { llama_set_residual_patch(ctx_, nullptr); }

void replay_session::decode(llama_token token, int position) {
    batch_.clear(); batch_.add(token, position, 0, true);
    if (llama_process(ctx_, LLAMA_PROCESS_TYPE_DECODE, batch_.get())) throw std::runtime_error("functional decode failed");
    llama_synchronize(ctx_);
}

std::vector<float> replay_session::logits() const {
    auto * values = llama_get_logits_ith(ctx_, -1);
    if (!values) throw std::runtime_error("missing functional logits");
    return std::vector<float>(values, values + llama_vocab_n_tokens(llama_model_get_vocab(llama_get_model(ctx_))));
}

void replay_session::replay_prefix(size_t count) {
    llama_set_residual_patch(ctx_, nullptr);
    llama_memory_clear(llama_get_memory(ctx_), true);
    if (prefill_batch_ == 1) {
        for (size_t i = 0; i < count; ++i) decode(tokens_[i], int(i));
    } else {
        for (size_t i = 0; i < count;) {
            batch_.clear();
            const size_t end = std::min(count, i + prefill_batch_);
            for (; i < end; ++i) batch_.add(tokens_[i], int(i), 0, false);
            if (llama_process(ctx_, LLAMA_PROCESS_TYPE_DECODE, batch_.get())) throw std::runtime_error("functional prefill failed");
        }
        llama_synchronize(ctx_);
    }
}

void replay_session::restore_prefix() {
    llama_set_residual_patch(ctx_, nullptr);
    const int position = int(tokens_.size()-1);
    if (checkpoint_.empty()) {
        replay_prefix(tokens_.size()-1);
    } else {
        llama_memory_clear(llama_get_memory(ctx_), true);
        if (llama_state_seq_set_data(ctx_, checkpoint_.data(), checkpoint_.size(), 0) != checkpoint_.size() ||
                llama_memory_seq_pos_max(llama_get_memory(ctx_), 0) != position-1) {
            throw std::runtime_error("sequence checkpoint restore failed");
        }
    }
}

void replay_session::prepare_reference(int horizon, bool checkpoint_replay) {
    const int position = int(tokens_.size()-1);
    if (checkpoint_replay) {
        replay_prefix(tokens_.size()-1);
        const size_t size = llama_state_seq_get_size(ctx_, 0);
        if (!size || size > 64U*1024U*1024U) throw std::runtime_error("sequence checkpoint budget exceeded");
        checkpoint_.resize(size);
        if (llama_state_seq_get_data(ctx_, checkpoint_.data(), size, 0) != size) throw std::runtime_error("sequence checkpoint capture failed");
        decode(tokens_.back(), position);
    } else {
        replay_prefix(tokens_.size());
    }
    original_ = logits();
    if (!llama_memory_can_rewind_last(llama_get_memory(ctx_), 0, position) ||
            !llama_memory_rewind_last(llama_get_memory(ctx_), 0, position)) throw std::runtime_error("last-token rewind refused");
    decode(tokens_.back(), position);
    reference_ = {logits()};
    require_replay_match(original_, reference_.front());
    for (int step = 0; step < horizon; ++step) {
        const auto token = llama_token(top_indices(reference_.back(), 1).front());
        continuation_.push_back(token);
        decode(token, position+step+1);
        reference_.push_back(logits());
    }
    if (checkpoint_replay) {
        restore_prefix();
        decode(tokens_.back(), position);
        replay_ = logits();
        require_replay_match(reference_.front(), replay_);
    }
}

void replay_session::restore_reference() {
    restore_prefix();
    decode(tokens_.back(), int(tokens_.size()-1));
}

void replay_session::apply_patch(const std::vector<float> & values, const std::vector<float> & expected_input) {
    restore_prefix();
    const int position = int(tokens_.size()-1);
    bool applied = false;
    llama_residual_patch_ref patch;
    patch.operation = llama_residual_patch_operation::replace;
    patch.layer = uint32_t(layer_); patch.absolute_position = position; patch.sequence_id = 0;
    patch.values = values.data(); patch.n_embd = values.size(); patch.applied = &applied;
    {
        patch_scope scope(ctx_, &patch);
        decode(tokens_.back(), position);
    }
    if (!applied) throw std::runtime_error("functional patch was not applied");
    const auto * captured = llama_get_embeddings_layer_inp_row(ctx_, uint32_t(layer_), 0, position);
    if (!captured) throw std::runtime_error("functional layer input unavailable");
    require_replay_match(expected_input, std::vector<float>(captured, captured+values.size()));
}

} // namespace alc
