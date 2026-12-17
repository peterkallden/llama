# ADR 0006: First finite-metric condensation sweep

Status: completed bounded research comparison; mixed results; no production promotion.

## Experiment

[ADR 0005](0005-independent-finite-calibration.md) admitted Qwen3 L0 and Qwen2.5 L14 through the predeclared independent ranking gate. The [finite condensation protocol](../finite-condensation-protocol.md) then froze every new learner on the same sixteen fitting endpoints before capturing the separately reserved sixteen final contexts. Ranks 4 and 8 compare ordinary PCA, finite-metric PCA and fixed-decoder functional latent prediction at identical FP32 byte counts. Full ordinary/weighted regression and archived methods remain controls.

The generic matrix operations are in `functional_condensation_math.py`, separately from the fixed-case runner `condensation_validation.py`. They reuse existing ridge regression and implement commuting low-rank metrics, weighted full regression, weighted PCA and row-dependent optimal functional teacher codes. Normal-equation and identity-metric tests pass. No task labels enter fitting, and original model weights remain frozen.

## Results and relations

The [complete results](../results/2026-12-17-finite-condensation.md) distinguish endpoint error from propagation. Functional latent prediction has higher mean endpoint KL than ordinary PCA in all four comparisons, but lower mean continuation KL over steps 1–3 in all four. This is not a uniform improvement across evaluation measures.

For Qwen2.5 L14 rank 4, both compact predictors store **61,460 FP32 bytes**:

| Measure | Ordinary PCA | Functional latent |
|---|---:|---:|
| Geometric residual MSE | 0.01307710 | 0.01325621 |
| Endpoint KL | 0.002930810 | 0.003353691 |
| Mean continuation KL, steps 1–3 | 0.003595233 | 0.002884348 |
| Authored forced-choice correct | 11/16 | 9/16 |

The continuation difference is -0.000710885 with a paired-context descriptive 90% interval [-0.001237743, -0.000159484]. The unchanged reference scores 9/16. Thus less geometric error, closer immediate logits, lower propagated error and more correct forced choices do not order these methods identically. Lower distribution error means closer reference behavior, not a generally better model. The same Qwen2.5 rank-4 continuation comparison also favors weighted PCA; intervals in the other functional-latent continuation comparisons cross zero. All these intervals describe a small authored sample, without a population or multiple-comparison guarantee.

For Qwen3 rank 8, weighted PCA has endpoint KL 0.001307011 versus ordinary PCA 0.001504550 at the same **73,764 bytes**. Its paired difference interval crosses zero, and continuation KL is higher. The functional latent variant does not establish a consistent overall advantage over the simpler baseline. Keep the unweighted full/compact references.

## Measurement-transfer limitation

New learner errors occupy a smaller scale than the archived errors used to build the finite metric. Every final whole-error norm for the new compact methods is below the first positive directional probe, implying that every projected component is in the zero-to-first-probe interpolation segment.

For ordinary PCA rank 8, median relative whole-error norm is **0.011438** on Qwen3, versus first positive probe **0.072513**; it is **0.047180** on Qwen2.5, versus first positive probe **0.136709**. These are state-space norm ratios, not acceptable behavioral tolerances. The old gate and calibrated bound cannot automatically validate a changed error population at these smaller scales. This observed mismatch is not proof of the cause of the mixed learner results.

## Decision and next checkpoint

Preserve all artifacts and negative results. Do not select or activate a production approximation from these sixteen final contexts, increase encoder complexity, or treat a JEPA-inspired label as evidence of superiority. Full dense regression storage is not minimal: sixteen fitting rows admit a sample-factor form. Actual compact methods have equal bytes; do not inflate a compression claim by comparing only with an unnecessarily dense full matrix.

The next bounded research checkpoint is measurement transfer: derive scales from the **current candidate's fitting errors**, validate finite measurement and ranking at those scales on separate calibration/held-out contexts, and evaluate both endpoint and multi-token output effects. Use the existing generic discovery/callback primitives; no task-specific core changes are needed. Do not tune against or reuse the consumed final outcomes as a new independent test. A sequence-aware callback may be investigated separately from endpoint-only KL, but changing the objective requires a new frozen comparison.

Broader contexts/backends, free-running behavior, longer horizons, production integration, online learning, teacher/student transfer and independent latent models remain open. Original FFN execution remains present during shadow validation; no net inference speedup or total-model memory reduction has been established.
