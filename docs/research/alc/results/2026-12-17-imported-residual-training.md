# First warm residual training on imported FlyDelta contexts

The shared continual sideband completed six updates, from v00000012 to v00000018, using 22 newly collected FFN references from imported historical model/smoke contexts. Four contexts from another declared source family were held out. Original-model and historical learner hashes remained unchanged; disabled/observed endpoint logits were exactly identical.

## Setup

Qwen2.5-1.5B-Instruct-Q4_K_M, SHA-256 `1adf0b11065d8ad2e8123ea110d1ec956dab4ab038eab665614adba04b6c3370`, FFN layer 14, width 1536. GPU `auto` placed 24 layers on CUDA0, remaining layers on CPU. Eight CPU threads and F16 KV were used. Full structured chat inputs used the existing formatter/tokenizer, native tool schemas, fixed template time and disabled thinking. Longest input: 455 tokens, within the preregistered 2048-token bound. Prefix prefill batch: 128. KV was cleared for each context.

Exact full-input deduplication (excluding generation length) yielded 26 contexts from 138 readable non-positive-only teaching relations. Source family `dataset.grouped-aggregation.v1` supplied 22 training contexts; `qwen.instruction-following.v1` supplied four held-out contexts. This explicit experimental partition is not generic semantic routing. Both namespaces remain provenance for one shared learner. Historical cross-context layer-input vectors were not used as residual targets.

The prior learner was copied with its exact replay/RNG state; the original store stayed unchanged. Rank 8, fixed decoder/normalization, 110,628 FP32 parameter bytes, replay reservoir 16, replay sample 8, penalty 0.02 and version retention 4 were unchanged. Batches were 4/4/4/4/4/2. Seen references increased from 112 to 134. All six parameter checkpoints were archived outside the bounded active store. Request pinning and final restart equality passed. No original weights or production inference were modified.

## Results

Mean squared FFN residual prediction error, averaged over coordinates then contexts:

| Cohort | Count | Before v12 | After v18 | Relative change |
|---|---:|---:|---:|---:|
| New training contexts | 22 | 0.2820958713 | 0.2708323116 | -3.99% |
| Held-out source family | 4 | 0.3788256285 | 0.3651058239 | -3.62% |
| Prior retained replay references | 16 | 0.00665851935 | 0.00664511393 | -0.20% |

Relative change uses each cohort's own before value. The prior replay sample is a small retained-memory diagnostic and participates in learning; it is not an independent forgetting benchmark. It is also from the previous reference protocol, unlike the new chat endpoint captures. Do not compare absolute MSE across these cohorts as a measure of task difficulty or quality.

Six updates took 4.15 seconds in total, including checkpoint export and invariant checks. Full reference collection, verification and training took 246.35 seconds; disabled and observed native executions took 92.08 and 94.41 seconds respectively. Process-tree maximum RSS was approximately 1.15 GiB. Active store size after training was 6,126,417 bytes, including replay and four retained versions. The small parameter size does not describe total training/store/reference-model memory.

## Interpretation and limits

This establishes that imported full contexts can feed frozen-reference observations into the existing warm learner, replay and version publication while retaining capacity. The geometric changes above do not establish better answers, downstream behavior, a causal benefit of replay, standalone knowledge, or useful growth. Four held-out historical smoke contexts from one family are too few for broad generalization claims. Source family overlap with earlier historical training was not independently audited; this is a holdout from this update stream, not a claim of never-before-seen knowledge.

Next evaluate the frozen prior and final checkpoint downstream on the same recorded inputs, without new training or tuning on the four held-out contexts. Broader independent contexts and positive-only/contrastive objectives remain future work; capacity growth is not implemented here.

Validation: affected native targets built; three focused CTests passed; 155 Python test executions passed (includes imported test classes repeated by discovery); Python type checks passed. Model proof is the separate actual GPU capture/training run above.
