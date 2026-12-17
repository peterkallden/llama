# Phase 1c conditioning results: 2026-12-16

See [conditioning protocol](../conditioning-protocol.md). This iteration changes the offline linear fitting path and shares the existing functional execution harness. The C++ engine and frozen model files are unchanged. No production policy or model weights were modified.

## Diagnosis and correction

The old E/P factorization and a single linear matrix have the same expressive capacity. The archived 200-step Adam coefficients were reproduced after extracting the shared gradient function. Finite-difference checks passed for both the latent and decoder/readout objectives. Minimum-norm training fits nearly eliminated latent prediction error, while the old Adam learner remained far above that attainable fit. This establishes a finite-step optimization gap in the initial linear implementation; it does not prove a unique causal explanation for its convergence rate.

Ridge (penalty 0.01), minimum norm (rcond 1e-8), archived Adam and archived direct-objective Adam were compared using old training and calibration data only. The teacher, decoder, input normalization and latent rank 32 were held fixed. Ridge was selected independently for both models by scenario-macro calibration output MSE. Its encoder is the fitted d-by-32 matrix and its predictor is the identity. No larger model was introduced. Invertibly rescaling target coordinates with the inverse decoder left the solved predictions unchanged to numerical precision.

| Model | Old Adam calibration MSE | Direct Adam calibration MSE | Ridge calibration MSE | Minimum-norm calibration MSE |
|---|---:|---:|---:|---:|
| Qwen3 0.6B Q8_0 | 14.88095 | 0.8480327 | 0.1142391 | 0.1143303 |
| Qwen2.5 1.5B Q4_K_M | 2.517664 | 0.99796 | 0.1126859 | 0.1127103 |

## Locked new functional test

After method selection, the selected artifact hashes, seven arms and new case-file hash were saved in a registration lock. There are four new validation and eight new final tasks per model, with balanced labels and distinct arithmetic problems. No new capture entered fitting. The old validation/final scores were not used for candidate selection. Both models completed 336 comparisons: 12 tasks x 7 arms x 4 endpoints, plus 12 last-token replay checks. All 48 identity endpoints and all replay checks per model had exactly zero logit difference. Disabled/observed endpoint comparisons were also exactly equal on all 12 new cases.

The same single-site FFN replacement and three reference-forced continuation tokens were used. This is a shadow quality experiment: it still computes the original FFN.

| Model | Arm | Correct / 8 | Unrestricted first-label correct / 8 | Mean KL step 0 | Mean KL step 3 |
|---|---|---:|---:|---:|---:|
| Qwen3 0.6B Q8_0 | conditioned_future_state_latent | 6 | 6 | 0.03449271 | 0.0004561795 |
| Qwen3 0.6B Q8_0 | identity | 5 | 5 | 0 | 0 |
| Qwen3 0.6B Q8_0 | legacy_future_state_latent | 6 | 4 | 0.2835361 | 0.005102556 |
| Qwen3 0.6B Q8_0 | legacy_residual_latent | 4 | 4 | 0.01582007 | 0.0004940193 |
| Qwen3 0.6B Q8_0 | linear_regression | 5 | 5 | 0.006452671 | 0.0008264093 |
| Qwen3 0.6B Q8_0 | pca_regression | 4 | 4 | 0.01796223 | 0.0005190978 |
| Qwen3 0.6B Q8_0 | zero | 5 | 5 | 0.08001274 | 0.002456945 |
| Qwen2.5 1.5B Q4_K_M | conditioned_future_state_latent | 4 | 4 | 0.04084263 | 0.0005146509 |
| Qwen2.5 1.5B Q4_K_M | identity | 4 | 4 | 0 | 0 |
| Qwen2.5 1.5B Q4_K_M | legacy_future_state_latent | 4 | 4 | 0.2633 | 0.0008732601 |
| Qwen2.5 1.5B Q4_K_M | legacy_residual_latent | 4 | 4 | 0.03632263 | 0.001102937 |
| Qwen2.5 1.5B Q4_K_M | linear_regression | 4 | 4 | 0.01443456 | 0.0008160987 |
| Qwen2.5 1.5B Q4_K_M | pca_regression | 5 | 5 | 0.03759088 | 0.0009323682 |
| Qwen2.5 1.5B Q4_K_M | zero | 5 | 3 | 0.6741255 | 0.01218563 |

## Interpretation and remaining limits

Qwen3 0.6B Q8_0: the conditioned future-state model has 8.22 times lower mean endpoint KL than its archived Adam predecessor on the eight new final tasks; 8/8 paired cases have lower KL. Full reports retain per-case metrics and exploratory case-bootstrap differences.
Qwen2.5 1.5B Q4_K_M: the conditioned future-state model has 6.45 times lower mean endpoint KL than its archived Adam predecessor on the eight new final tasks; 8/8 paired cases have lower KL. Full reports retain per-case metrics and exploratory case-bootstrap differences.

This closes a large optimization gap in the linear PoC and improves its approximation of the reference distribution on this fresh fixture. It does not show a general JEPA advantage: full residual ridge remains a stronger functional baseline, and input-PCA regression is also competitive. Answer accuracy is reported separately and is not sufficient to establish functional equivalence or new knowledge. The selected model is a closed-form linear sideband with a fixed PCA target, not a complete good-view JEPA or online learner.

The old training/calibration MSE reductions cannot be equated to gains in task capability; those aggregate state metrics include repeated prompt prefixes and all token positions. The new functional test evaluates the final prompt token separately. Even its eight final cases remain one small constructed raw-text arithmetic family. Source-model weights, layer, rank and decoder stayed fixed; no candidate was promoted.

Next work should compare conditioned residual prediction and functionally relevant representations against the strong baselines, with new held-out evaluation after method changes. Genuine good-view equivalence training and SIGReg/EMA experiments require separate contracts and evidence. Broader agent tasks, teacher-disabled transfer, online adaptation, native GPU projection and measured net speedup remain open.
