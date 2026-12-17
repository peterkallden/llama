# Phase 1c: residual conditioning follow-up

The numerical fitter and predictor accept arbitrary matrices and sideband coefficients. Arithmetic cases, fixed rank/seed, train/calibration selection and task scoring remain in the experimental driver. The numerical routines do not read task identities or answers. This is a reusable offline reference implementation, not native production activation.

Both models selected ridge with penalty 0.01 using only the archived training/calibration partitions. Rank 32, seed 11, target PCA and decoder remain fixed. New first operands 143-176 are disjoint from both previous fixtures. There are four validation and eight final cases per model; all seven declared arms and four endpoints were evaluated.

| Model | Arm | Final correct / 8 | Prompt KL | Step-3 KL |
|---|---|---|---|---|
| qwen3 | conditioned_residual_latent | 3 | 0.01680329 | 0.00062902 |
| qwen3 | identity | 3 | 0.00000000 | 0.00000000 |
| qwen3 | legacy_future_state_latent | 5 | 0.25686437 | 0.00619025 |
| qwen3 | legacy_residual_latent | 3 | 0.01607425 | 0.00064983 |
| qwen3 | linear_regression | 3 | 0.00698392 | 0.00037789 |
| qwen3 | pca_regression | 3 | 0.02158142 | 0.00040251 |
| qwen3 | zero | 4 | 0.07301805 | 0.00276671 |
| qwen25 | conditioned_residual_latent | 4 | 0.02321123 | 0.00130912 |
| qwen25 | identity | 4 | 0.00000000 | 0.00000000 |
| qwen25 | legacy_future_state_latent | 4 | 0.31775059 | 0.00164754 |
| qwen25 | legacy_residual_latent | 4 | 0.02400335 | 0.00145325 |
| qwen25 | linear_regression | 4 | 0.00846518 | 0.00051671 |
| qwen25 | pca_regression | 4 | 0.03268585 | 0.00098690 |
| qwen25 | zero | 4 | 0.75025114 | 0.01486487 |

## Interpretation and boundaries

Improved calibration vector MSE does not guarantee improved held-out functional KL. Compare the selected residual model with its archived residual predecessor and with full residual ridge; do not infer a JEPA advantage from the solver change. The small same-family fixture is descriptive evidence, not proof of broad task generalization. A latent representation trained for functionally relevant information remains an open research step.

Disabled/observed logits match exactly on all twelve cases per model. All twelve rewind checks and 48 identity endpoints per model have zero maximum logit difference. Each completed run has 336 candidate comparison endpoints. The legacy proposal refactor was independently compared on both old fixtures: submitted float32 vectors are identical, with only float64 reassociation differences below 4e-15. Both CTest registrations pass (14 Python unittest cases plus C++ contracts), as does scoped ty. C++ source and the continuation binary are unchanged in this Python-only iteration.

Stored inference coefficients would require 274436 bytes for Qwen3 or 409604 bytes for Qwen2.5 in float32, including normalization and means. This is a scalar-count estimate; no packed float32 export is implemented. JSON artifacts also retain the target teacher and provenance. The original FFN is still computed. No net speedup, online knowledge consolidation, full JEPA, semantic good-view learning or cross-model transfer is demonstrated.

Full reports, selections, validation provenance and current source bundle are exported with the `alc-phase1c-residual-` prefix in the chat outputs directory. Large captures and run logs remain in the workspace run directories.
