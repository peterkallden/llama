#pragma once

#include "../../../src/llama-adapter.h"
#include <memory>
#include <string>

// A frozen deployment snapshot, separate from the learner and its writable
// version store. The host owns it for the complete resident-context lifetime.
class common_agent_alc_adapter {
public:
    static std::unique_ptr<common_agent_alc_adapter> load(
        const std::string & artifact, const std::string & artifact_sha256,
        const std::string & model_path);
    void bind(llama_context * context) const;
    const std::string & version() const { return version_; }
    const llama_ffn_predictor_ref & predictor() const { return predictor_; }
private:
    ggml_context_ptr context_;
    ggml_backend_buffer_ptr buffer_;
    llama_ffn_predictor_ref predictor_;
    std::string version_;
    int32_t width_ = 0;
};
