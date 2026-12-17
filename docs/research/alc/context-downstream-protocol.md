# Frozen context-weighted predictor downstream confirmation

The user explicitly authorizes downstream execution of the saved scalar-context predictors after ADR 0010. This run measures actual behavior at identical parameter-byte budgets; it does not refit predictors or recollect reference activations/sensitivity profiles.

## Fixed scope

Use all eighteen saved offline artifacts, including geometric, endpoint-context and continuation-context objectives at rank4, rank8 and full regression for Qwen3 L0 and Qwen2.5 L14. Same-size alternatives have identical stored FP32 parameter bytes including normalization and bias. Freeze artifact hashes, parent study/learner locks, source snapshot, binary hashes and reused capture/case hashes before execution.

Reuse the recorded base800 final reference activations and the same sixteen authored contexts per model. Previously computed offline diagnostics used these contexts; this is measured confirmation of frozen predictors on existing contexts, not a new independent generalization test. Base700 remains unused. All choices remain fixed regardless of measured outcome.

Run the existing native probe engine in serial GPU processes with automatic fitting, eight CPU threads, context128 and F16 KV. At each context, replace one FFN boundary state with each saved predictor's reconstruction, then run original-model downstream transformations. Compare endpoint output and three separately normalized original-reference-forced continuation steps. Original weights remain frozen; no approximation is activated in production.

Nine predictor arms plus identity are measured per context. This yields 640 comparison rows per model (16 contexts ×10 arms ×4 frames), 1,280 total, plus checkpoint/replay checks and reference work. Sensitivity pairs and response profiles are disabled. The native process still executes its own reference/replay controls; cached activation capture and the costly sensitivity sweep are not repeated.

## Required integrity

Verify the cached reference execution metadata, checkpoint/replay logits and identity outputs. At every context and all four steps, the new geometric full/rank4/rank8 comparison rows must exactly reproduce the old native measurements except the arm name. A mismatch invalidates the run instead of being interpreted as an improvement. Recheck sources, binaries, model files, saved predictor hashes, case files and reused input bindings after execution.

## Evaluation and interpretation

Measure actual reference-to-candidate KL, logit errors, top-token agreement and authored forced-choice outcomes. Report endpoint and mean three-step continuation KL separately, with maxima and per-context paired differences at each identical budget. Compute descriptive paired-context bootstrap90% intervals for mean KL differences using1,000 whole-context resamples, seed113. These are sample summaries, not universal or multiple-comparison guarantees, and do not select a new learner.

Recompute Pareto dominance using actual endpoint mean KL, actual continuation mean KL and FP32 parameter bytes. First report the nine-method geometric/scalar-context comparison per model. Separately report the combined frontier including previously measured spatially weighted methods on the exact same contexts; exclude duplicate old geometric controls only after exact replay is confirmed. No new forecasts enter measured Pareto analysis. No acceptance tolerances or automatic selected winner are invented.

Compare the earlier offline forecasts with these new measured values descriptively, without refitting or retroactively changing the offline predictions. Record negative and mixed results. The primary question is preserved behavior versus size; superiority over another sensitivity estimator is not an admission requirement.
