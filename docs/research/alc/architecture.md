# Architecture and integration analysis

## Existing implementation, verified on the base revision

| Responsibility | Existing seam | Reuse decision |
|---|---|---|
| Selective tensor observation | `common_params::cb_eval`, `common/debug.cpp::common_debug_cb_eval`, `examples/eval-callback/eval-callback.cpp` | Reuse scheduler ask/read contract and backend-neutral `ggml_backend_tensor_get`; do not use the debug callback itself because it requests every node. |
| Dense Qwen boundaries | `src/models/qwen2.cpp`, `src/models/qwen3.cpp` | `ffn_inp` is attention output plus its input residual; `l_out` follows FFN residual addition and optional cvec. Reject cvec/adapters. Initially exclude the final layer, where output-row pruning changes row identity. |
| Layer input capture | `src/llama-ext.h::llama_set_embeddings_layer_inp` and row accessors | Useful for future functional replay; not enough alone to distinguish attention and FFN residuals. |
| Causal patching | `llama_set_residual_patch`, model `build_residual_patch`, `pocs/agent/recirculation/llama-backend.h` | Future downstream continuation probe can replace a layer input. Reuse this seam after verifying model/memory capability and position alignment. Do not mutate callback tensors. |
| Replay and rollback | `llama_memory_supports_rewind_last`, `llama_memory_can_rewind_last`, `llama_memory_rewind_last`, recirculation adapter | Availability is capability-dependent. The recirculation adapter owns a fresh CPU context; it is not automatically a GPU-capable production rollback mechanism. No rollback is required for the initial read-only observer. |
| FlyDelta representation evidence | `flydelta-capture.h`, `flydelta-basis.h`, `flydelta-hidden-state-hook.h` | Reuse alignment/provenance concepts. Behavior deltas are candidate-minus-baseline, unlike ALC within-operation residuals. Do not relabel them or bypass verified-transition admission. |
| Persistence | `flydelta-artifact-store.h`, adaptation evidence/store APIs | FlyDelta's immutable bounded JSON artifacts have FlyDelta-specific validation and lifecycle. Use experimental versioned JSON files for ALC, not fake FlyDelta artifacts or a second production database. |
| Verified outcomes | `common/agent/adaptation/semi-oracle.h`, `semi-oracle-search.h`, FlyDelta `oracles/` | Future functional tests should consume host verdicts for supported rule/tool families. An arbitrary model answer is not an oracle verdict. |
| Experimental build | `pocs/agent/CMakeLists.txt`, recirculation opt-in target and CTest patterns | Independent `LLAMA_ALC_POC` option. No production FlyDelta dependency or new core API. |

## Initial data flow

The runner fingerprints the model, executable, cases and experimental sources. A fresh process loads the frozen model for each disabled/observed run. Within a process each scenario clears the exclusive KV memory, teacher-forces at most 64 raw-text tokens, and uses explicit positions and sequence zero. No chat template is applied. After each synchronized decode the host writes captured vectors. Only a completion-marked capture enters analysis.

The callback requests `ffn_inp-L` and `l_out-L` for layers zero, middle and depth minus two. At `ffn_inp`, the ADD node's second source is the pre-attention residual on these exact architectures. Read it while the ADD dependency is live. Save the ADD result as both attention output and FFN input. Read `l_out` as FFN output, requiring an ADD node. All tensors must be contiguous F32, one row, and model width. The callback catches exceptions and reports failure after synchronization; it never throws through C callbacks or mutates tensors.

Offline fitting partitions by boundary and supplied scenario split. Train-only normalization, PCA teacher, decoder and ridge fits are stable for the run. The learned student and predictor update only offline. Candidates remain ineligible for production, regardless of prediction error.

## Limits and next seams

The observer deliberately synchronizes and transfers a few vectors. Its runtime overhead is real; requesting intermediate nodes can change scheduler splitting and numerical execution. Disabled versus observed logits must be compared. Ordinary inference has no ALC callback, storage or parameter update. The PoC does not establish a zero-overhead production switch.

The residual alone is not Markov state: attention depends on exact prefix/KV, positions, RoPE and sequence. Scenario and prefix are necessary provenance, not a sufficient learned attention state. FFN approximation is the first plausible continuation experiment because it does not omit attention KV updates.

A future functional probe must run the full prefix, propose an FFN output replacement at the next layer input through the existing patch API, continue reference layers, compare logits and verified outcomes, and preserve subsequent KV consistency. The last-layer boundary requires a separate mapping. It must remain an offline/shadow experiment until rollback, synchronization, compatibility, uncertainty and net cost are validated.

GPU-side projection is a later optimization: building projection/statistic nodes may reduce readback, but changes the graph and needs backend-specific measurements. The current backend tensor getter supports GPU readback; it does not itself execute a latent projection on GPU.

Code tools located the debug callback semantically with clangd. Their index coverage was reported unknown and the project graph had no recirculation nodes. Source inspection supplies the integration evidence; neither tool result establishes full call-path coverage.

## Phase 1b implementation and evidence

`pocs/agent/alc/functional.py` prepares model-bound, fixed-rank proposals from training-only sidebands and the source reference capture. `functional.cpp` reuses layer-input capture, residual replacement and last-token rewind. It reconstructs the full prefix between longer branches, validates the pre-patch layer input, requires applied receipts, and verifies identity replacements across three reference-forced future tokens. Source/library state is never restored by treating arbitrary multi-token history as a last-token rewind. Both dense-Qwen GPU runs passed all identity and replay controls. The semantic provider supplied a bounded rewind function extent; the memory restrictions were additionally checked in source and actual model execution.

See [functional protocol](functional-protocol.md) and [results](results/2026-12-15-phase1b-functional.md). This closes the initial continuation/sensitivity implementation seam. Good-view learning, online updates, production graph omission and cross-model bridges are still separate stages.

## Responsibility refactor

The current [code ownership map](code-structure.md) separates capture/predictor/provenance artifacts, numerical linear fitting, process execution, measured records, estimated impact, answer outcomes and a native replay session. Existing research CLIs and stored schemas remain stable. Historical results retain their original producer identity.
