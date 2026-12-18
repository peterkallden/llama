#pragma once

#include "common.h"
#include "llama.h"
#include <cstdint>
#include <vector>

namespace alc {

// Model-bound sequence ownership. The caller retains the model/context lifetime;
// this session owns checkpoint data, patch lifetime and reference continuation.
class replay_session {
public:
    replay_session(llama_context * ctx, int layer, std::vector<llama_token> tokens, size_t prefill_batch = 1);
    ~replay_session();
    replay_session(const replay_session &) = delete;
    replay_session & operator=(const replay_session &) = delete;

    void prepare_reference(int horizon, bool checkpoint_replay);
    void decode(llama_token token, int position);
    void restore_reference();
    std::vector<float> logits() const;
    void apply_patch(const std::vector<float> & values, const std::vector<float> & expected_input);

    const std::vector<float> & original() const { return original_; }
    const std::vector<std::vector<float>> & reference() const { return reference_; }
    const std::vector<llama_token> & continuation() const { return continuation_; }
    const std::vector<float> & checkpoint_replay_logits() const { return replay_; }
    size_t checkpoint_bytes() const { return checkpoint_.size(); }

private:
    void replay_prefix(size_t count);
    void restore_prefix();
    llama_context * ctx_;
    int layer_;
    size_t prefill_batch_;
    std::vector<llama_token> tokens_;
    common_batch batch_;
    std::vector<uint8_t> checkpoint_;
    std::vector<float> original_, replay_;
    std::vector<std::vector<float>> reference_;
    std::vector<llama_token> continuation_;
};

} // namespace alc
