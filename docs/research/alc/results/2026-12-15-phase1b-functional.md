# Phase 1b functional results: 2026-12-15

The opt-in ALC PoC now evaluates proposed FFN outputs through downstream model execution. The original weights remain frozen. No production inference policy is changed. See [functional protocol](../functional-protocol.md).

## Implemented and checked

The capture reader rejects missing advertised layers, operations and positions, inconsistent token IDs and misaligned attention/FFN states. Encoder, predictor and target rank/variance diagnostics are separate. The old low-rank baseline is explicitly labeled output-PCA-truncated ridge. A separate fixed-PCA latent experiment predicts the upcoming FFN output, in addition to the residual objective.

Current CUDA targets built successfully. Both CTest targets pass: nine Python cases and one C++ metric/replay contract executable. Scoped `ty` and changed-file text checks pass. Four GPU processes captured disabled/observed data serially; two subsequent functional GPU runs completed. The actual command order was capture/analysis Qwen3, functional Qwen3, capture/analysis Qwen2.5, functional Qwen2.5.

Each source capture contains 32 exact-arithmetic scenarios. Splits are 8 discovery, 12 training, 4 calibration, 4 validation and 4 final evaluation, balanced between A and B in every split. There are 335 training observations per boundary. The middle FFN, rank 32 and seed 11 were fixed before this protocol was evaluated. All eight validation/evaluation scenarios were probed, irrespective of disagreement. Each model produced 384 comparisons: 8 scenarios x 12 arms x 4 endpoints, plus replay and sensitivity receipts. These are not 384 independent tasks.

## Discovery differences

The models disagreed on 4 of 8 discovery scenarios: Qwen3 alone was correct on 1, Qwen2.5 alone on 3, both correct on 2 and both incorrect on 2. These are answers in this raw-text two-label fixture, not a general model capability ranking. The highest-ranked next token was one of the declared labels on all eight discovery cases for both models. No final-evaluation case was selected or fitted based on disagreement.

## Functional results

Accuracy below is the exact forced A/B choice at the prompt endpoint. KL uses the full-vocabulary reference distribution at temperature one. Step 3 follows three identical reference-greedy continuation tokens; it is not free-running candidate generation.

| Model | Arm | Correct / 4 | Greedy first-label correct / 4 | Mean KL step 0 | Mean KL step 3 |
|---|---|---:|---:|---:|---:|
| Qwen3 0.6B Q8_0 | identity | 2 | 2 | 0 | 0 |
| Qwen3 0.6B Q8_0 | zero | 2 | 2 | 0.070417 | 0.00155155 |
| Qwen3 0.6B Q8_0 | mean | 2 | 2 | 0.0676663 | 0.00095145 |
| Qwen3 0.6B Q8_0 | linear_regression | 2 | 2 | 0.00470767 | 0.000405844 |
| Qwen3 0.6B Q8_0 | pca_regression | 2 | 2 | 0.00620277 | 0.000500621 |
| Qwen3 0.6B Q8_0 | matched_direct_residual | 2 | 2 | 0.00473153 | 0.000604147 |
| Qwen3 0.6B Q8_0 | linear_jepa_inspired | 2 | 2 | 0.00670604 | 0.000813902 |
| Qwen3 0.6B Q8_0 | future_state_latent | 1 | 0 | 0.223275 | 0.00552244 |
| Qwen2.5 1.5B Q4_K_M | identity | 1 | 1 | 0 | 0 |
| Qwen2.5 1.5B Q4_K_M | zero | 0 | 0 | 0.583832 | 0.0178833 |
| Qwen2.5 1.5B Q4_K_M | mean | 0 | 0 | 0.40091 | 0.00990347 |
| Qwen2.5 1.5B Q4_K_M | linear_regression | 1 | 1 | 0.0119138 | 0.000815598 |
| Qwen2.5 1.5B Q4_K_M | pca_regression | 1 | 1 | 0.0282003 | 0.0021186 |
| Qwen2.5 1.5B Q4_K_M | matched_direct_residual | 1 | 1 | 0.031389 | 0.00124214 |
| Qwen2.5 1.5B Q4_K_M | linear_jepa_inspired | 1 | 1 | 0.0287715 | 0.00126631 |
| Qwen2.5 1.5B Q4_K_M | future_state_latent | 2 | 2 | 0.440099 | 0.00510028 |

## Interpretation

Both models passed all last-token rewind and identity-substitution checks with exactly zero maximum logit difference, including all three continuation steps. Their disabled/observed captures also had zero endpoint logit difference. These checks cover the sampled cases and this exclusive-context CUDA configuration; unsupported memory is rejected.

Residual-latent prediction retained aggregate final forced-choice accuracy for both models, but changed their full distributions. Future-state latent prediction decreased Qwen3 from 2/4 to 1/4 and increased Qwen2.5 from 1/4 to 2/4. These mixed four-case outcomes establish neither a general quality improvement nor functional equivalence. Mean and zero-residual controls also show why matching aggregate accuracy alone is insufficient. No candidate was promoted.

Post-hoc diagnostics, without parameter changes, separate representation reconstruction from learned prediction. For Qwen3, the rank-32 oracle PCA reconstruction MSE on final observations is about 0.131 while learned future-output prediction MSE is about 16.36; training MSE is already about 22.67 versus oracle 0.094. Qwen2.5 shows the same qualitative gap (final 2.39 versus oracle 0.133). The oracle uses the actual target and is not an executable prediction baseline. This gap motivates investigation of optimization and target/loss conditioning before increasing capacity; it does not identify a unique cause or establish functional adequacy of the PCA subspace. Final evaluation was not used for refitting or selecting a new candidate.

The current artifact reader also explicitly validates model, layer, operation and capture layout. These final admission checks and their regression test were added after the GPU probes. Re-preparing all 96 vectors per model with the strengthened reader produced bit-identical FP32 patch values to the executed probes. The model executable is unchanged. Exact executed source bytes are retained under each run's `sources/`; the source bundle contains executed and current versions.

## Remaining work

Phase 1c should investigate training convergence and target/loss choices against the stronger regression baselines, with new locked evaluation after any method selection. Genuine good-view equivalence learning, EMA/SIGReg comparisons, broader agent/tool tasks, free-answer trajectories, online learning, cross-model transfer and measured net speedup remain open. The shadow probe computes the original FFN before replacing its result and cannot establish speedup.
