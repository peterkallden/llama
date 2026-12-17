# ADR 0012: Separate reusable responsibilities from historical studies

Status: implemented and verified; no research algorithm or production activation change.

## Implementation

The [ownership map](../code-structure.md) defines numerical linear fitting, reference/predictor/provenance artifacts, native process/probe adapters, measured records, estimated impact, answer outcomes and measured representation evaluation. New context-compression and downstream workflows use these responsibilities directly. A reference reader no longer loads or computes an unused archived baseline predictor. Existing study/CLI imports remain argument-compatible facades over one implementation.

The native `replay_session` owns checkpoint data, prefix restoration, last-token replay, reference continuation and applied patch lifetime. The executable retains verified architecture/capability limits, CLI/probe decoding, output encoding and numerical callback orchestration. No llama production graph, original model weight, task fixture or acceptance threshold changes.

Whole-error forecasts accept norms directly instead of encoding a synthetic projected-error observation. Task correctness and original-answer preservation are separate evaluation functions. The answer audit is now a repository CLI. Source snapshots include owned submodules/native files, while old receipts retain their original producers and schemas.

## Verification

- Both ALC CTests pass; the Python suite now contains 60 cases, including boundary/provenance/answer/domain contracts. Type checking passes.
- Offline refitting reproduces all 18 saved FP32 predictor parameter arrays and resident parameter bytes exactly. Original activation diagnostics and KL forecasts are identical.
- Current final-source forecasting matches all 36 original model/objective/budget/method forecast sets exactly.
- Newly encoded downstream probes are byte-identical to both saved probe files.
- The rebuilt native executable reproduces all 1,280 old downstream comparisons and full summaries exactly except elapsed time. Each model covers 16 contexts, nine predictor arms plus identity, and four token frames.
- A retired fitting profile per model reproduces all four response frames exactly, exercising 84 finite-response callbacks in total. The Qwen3 rebuild-prefix path additionally reproduces 40 checkpoint-path comparison rows on one retired context.
- Answer audit and Pareto results from three historical study formats reproduce exactly. Six saved protocol/result files remain byte-identical. Model/runtime shared libraries match the original downstream execution.

An initial native compile exposed the extracted session's formerly indirect `llama-adapter.h` dependency. Adding its explicit include fixed the build. A verification-script lookup assumed the oldest Pareto report lived inside its study folder; it actually resides in the prior output package. The saved-data audit was corrected without rerunning models or changing historical data.

After native verification, the Python-only nonfinite forecast guard and its test were finalized. Their semantics preserve the previous unavailable/None behavior. Final CTests/type checks and all 36 forecast sets pass. Native execution snapshots are retained separately from final analysis sources; no old receipt is rewritten to claim it used later code. Native/runtime/parameter math did not change after its model-backed verification.

## Boundaries

This refactor verifies equivalence in the existing dense-Qwen experimental scope. It establishes no new compression quality, free-running behavior, model compatibility, speedup or production readiness. Historical drivers are not all rewritten or relocated, and no universal workflow engine or parallel persistence system is introduced. Their stable facades allow gradual migration when responsibilities change.
