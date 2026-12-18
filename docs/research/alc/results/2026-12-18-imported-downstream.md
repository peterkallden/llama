# Frozen imported-context downstream comparison

At equal capacity (110,628 FP32 parameter bytes, rank 8), v18 is closer to the original endpoint distribution on average than v12. Continuation results are mixed, and the explicit tool-payload audit is unchanged. One strict-format regression returns to the original model's own mistake. These observations distinguish teacher fidelity from instruction quality.

## Setup and controls

Reuse all 22 training contexts and four update-held-out contexts from [warm imported-material training](2026-12-17-imported-residual-training.md). No fitting, new cases, checkpoint selection or production activation occurs. Both saved checkpoints and original Qwen2.5 1.5B Q4_K_M weights remain frozen. Model identity, FFN layer 14, width 1536, full chat template, tools, fixed template time, disabled thinking, prefix batch 128, F16 KV and GPU-auto placement match the original capture. The 2048-token context accommodates every full prompt and the registered response budget.

The existing functional replay session applies one prompt-end FFN-output replacement, then uses the original model on every subsequent token. This is a shadow intervention after computing the full FFN, not a continuous predictor, skipped computation, independent sideband or speedup test. Free responses use greedy decoding without grammar constraints, sampling or host tool execution; EOG or 128 generated tokens bounds each response.

All 26 original endpoint logit vectors reproduce the archived capture exactly. Checkpoint/rewind and all identity-arm comparison rows have zero logit error. Identity free responses exactly match original tokens in all contexts. GPU placement/cache metadata match; source, model and input bindings pass. All 104 responses (original, identity, v12, v18) reach EOG within the cap. A separate legacy raw-text/A-B probe also exactly reproduces its four archived identity comparison rows with the new binary.

## Distribution preservation

KL is `KL(original || candidate)` at matching prefixes. Endpoint is the prompt's final-token distribution. Continuation uses three original-greedy-forced tokens; its mean averages those three steps equally and then contexts equally. It is not KL between diverged free answers.

| Cohort | Measurement | v12 | v18 |
|---|---|---:|---:|
| 22 training contexts | Endpoint mean KL | 0.183979824 | 0.154883425 |
| 4 update-held-out contexts | Endpoint mean KL | 0.521501471 | 0.395740996 |
| 22 training contexts | Steps 1–3 mean KL | 0.010219082 | 0.011901655 |
| 4 update-held-out contexts | Steps 1–3 mean KL | 0.057493580 | 0.049250921 |

Endpoint KL falls in 16/22 training contexts and 4/4 held-out contexts. The held-out mean is strongly affected by the generic instruction context `ea856250…` (1.59497 -> 1.23622); the other three also fall (0.16479 -> 0.13904, 0.20981 -> 0.12726, 0.11643 -> 0.08044). This small, historical smoke holdout does not establish broad generalization or independently novel knowledge.

Continuation is not uniformly improved: training step-2 mean KL rises from 0.016728722 to 0.023670533. Held-out step 1 and step 3 also rise slightly, while step 2 falls. Endpoint top-1 agreement is 17/22 -> 18/22 on training and 3/4 -> 3/4 on held-out contexts.

## Actual answers and prompt-relative assessment

V12 and v18 generate exactly identical token sequences in 23/26 contexts. Equality to original is 14/22 -> 15/22 on training, and 2/4 -> 1/4 on held-out contexts: 16/26 in total for both. Equality is a preservation statistic, not a correctness score.

A separate explicit per-case prompt audit compares decoded JSON payloads against the requested canonical operation/arguments, recording native tool-call and Markdown wrappers separately. Payload matches are 18/22 for original, v12 and v18. This is not host execution, a verifier-approved success rate, or an end-to-end agent benchmark. Four cases remain outside that check: one selects aggregation despite an explicit describe instruction; three contain malformed or noncanonical tool/argument structures. Some historical prompts use ambiguous placeholder tool shapes. Their interpretation and every raw answer are retained for review, rather than relabeling these failures as successful execution.

### Format regression despite better original fidelity

Context `material-2dac05f7a7029b18f9fca62e` explicitly requests one JSON object and no prose:

```json
{"name":"statistics.describe","arguments":{"dataset":"dataset://local/sales"}}
```

V12 returns this object as plain JSON. V18 returns the same object inside a Markdown `json` fence, as does the original model. Endpoint KL falls from 0.066427780 to 0.033882911, while compliance with the plain-JSON requirement regresses relative to v12. The payload is unchanged. This demonstrates why closeness to the original is insufficient as a task-quality criterion.

### Changed but still appropriate wording

The held-out cat instruction requests one short sentence about a cat. Original and v12:

> A cat is a small carnivorous mammal known for its agility and typically has a round face and retractable claws.

V18:

> A cat is a small, furry animal with a tail and sharp claws.

Both satisfy the visible instruction under manual review; the new wording is shorter. The river instruction produces “A river flows through the landscape.” in both v12/v18, versus the original's “A river flows through the landscape, carrying water and life.” The generic prompts also remain single-sentence replies. None supplies evidence of a newly learned factual capability.

The third v12/v18 response change is `material-45188ff7651625015906b2e9`: both violate its explicit describe instruction by selecting aggregation. V18 changes incorrect arguments from `fields=[amount], groupby=[region]` to `fields=[region], dataset=...`; this is an altered failure, not a correction. No dataset call is executed to infer additional consequences.

## Conclusion and next boundary

The first training integration preserves much observed behavior at the same parameter size and reduces average endpoint KL. It does not show a general answer-quality improvement, uniformly better multi-token propagation, greater compression or a benefit of capacity growth. Original-reference objectives can also reproduce original mistakes. Preserve distribution fidelity, task intent and output-format checks as separate observations before evaluating later learning objectives.

The current single-intervention protocol is complete. Continuous per-token use, downstream replay-retention coverage, broader independent contexts and preference/positive-negative objectives remain open. No automatic acceptance or production promotion follows these results.

Validation: affected native target builds; three focused CTests pass (the Python CTest executes 93 tests); type checks pass; actual 26-context GPU execution and separate legacy GPU control pass. Native main execution takes 612.99 seconds; full driver takes 632.66 seconds, with process-tree max RSS about 1.15 GiB. These timings include reference checks and multiple generated controls, not production inference throughput.
