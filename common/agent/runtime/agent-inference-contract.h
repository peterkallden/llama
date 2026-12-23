// Host-neutral model and inference configuration.
//
// CLI, daemon and Android adapters may translate their platform-specific
// configuration into these values.  Keep this header free of CLI argument
// parsing, filesystem policy and Android/JNI types.
#pragma once

#include <cstddef>
#include <memory>
#include <string>

class common_learning_lifecycle_store;

// These names describe runtime providers, not user-interface entrypoints.
// `cli` is retained for compatibility with the existing direct llama.cpp
// provider; a future rename can be handled at the adapter boundary.
enum class agent_inference_backend {
    cli,
    server_context,
    http,
};

struct common_agent_inference_options {
    // The host resolves this to an accessible model location before creating
    // a session.  Android may therefore populate it from app-private storage.
    std::string model;
    int n_predict = -1;
    int n_gpu_layers = 0;
    bool fit_params = true;
    int n_threads = 2;
    size_t context_size_tokens = 0;
    int n_parallel = 1;
    int n_sequences = 1;
    // Resident agent contexts must leave a device-memory margin for
    // FlyDelta overlays, compact diagnostic reductions and transient arm
    // batches when fit_params is enabled.  This is a host policy seam, not
    // a search or evidence setting.
    bool reserve_flydelta_workspace = true;
    // A typed host decision. The server-context host applies this before the
    // resident model is loaded; it does not consult process environment for
    // agent runtime behavior.
    bool per_sequence_cvec_batch = false;
    // Experimental refinement of the per-sequence cvec batch.  When the
    // physical batch has a common low-rank basis, keep that basis factorized
    // until the model graph instead of flattening one d-vector per sequence.
    // This is deliberately separate from the general batch opt-in: existing
    // requests retain the established sparse/dense behavior by default.
    bool per_sequence_factorized_cvec_batch = false;
    // Teacher-forced scoring can reduce target-token log probabilities in the
    // model graph and return one scalar per output. `cpu` keeps the legacy
    // host reduction; `backend` requires non-CPU graph placement; `auto` uses
    // graph reduction when available and retains a CPU-safe fallback.
    std::string teacher_scoring_backend = "auto";
    // Explicitly carries --agent-trace into the resident context.
    bool agent_trace = false;
    std::string mmproj;
    // Programmatic experiment opt-in; normal agent sessions leave this off.
    bool experimental_recirculation_auto_reuse = false;
    std::shared_ptr<common_learning_lifecycle_store> recirculation_journal;
    std::string recirculation_model_profile_fingerprint;
    std::string alc_artifact;
    std::string alc_artifact_sha256;
    bool collect_execution_identity = false;
    std::string learning_profile_id;
};
