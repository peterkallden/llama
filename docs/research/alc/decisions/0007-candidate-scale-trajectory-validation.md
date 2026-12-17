# ADR 0007: Candidate-scale and trajectory measurement validation

Status: completed measurement checkpoint; no admitted weighted learner follow-up.

## Implementation and evidence

The [locked protocol](../measurement-transfer-protocol.md) keeps the eight current candidate predictors frozen and derives the measurement basis/scales from compact fitting errors. The generic C++ `measure_profiles` observes one to four independent distribution frames per callback. The old single-frame API is a wrapper; a retired GPU pilot reproduces legacy numeric records exactly. Each frame has its own normalization/reference KL. The continuation objective averages per-step KL at original-reference-forced steps 1–3, rather than flattening logits or claiming joint sequence KL.

The [complete results](../results/2026-12-17-measurement-transfer.md) comprise 112 state profiles, 448 distribution-frame profiles, 4,704 callbacks and 18,816 profile decode frames. Reference/checkpoint/identity checks match exactly. Every original model and candidate parameter file remains hash-identical; source/binary/case/capture bindings and shared-library hashes are recorded. The C++ build, both ALC CTests (including thirty Python cases) and Python type checks pass.

All directions/scales precede measurement, coefficients precede calibration, margins precede the new final capture. Sixteen original fitting and twenty-four original calibration contexts retain their roles. Sixteen new final values per model/layer are disjoint from the five preceding fixture partitions; the semantic scope is still the same eight authored families. No new learner is trained in this sweep.

## Held-out results

Each row has complete matched coverage: sixteen contexts, with eight correlated method errors kept together for calibration/bootstrap.

| Model / metric | Response Spearman | Geometry | Rotated coefficients | Independent ranking gate | Context upper coverage |
|---|---:|---:|---:|---|---:|
| Qwen3 L0 endpoint | 0.4979 | 0.0568 | 0.4816 | Failed | 16/16 |
| Qwen3 L0 continuation | 0.5927 | 0.1113 | 0.5754 | Failed | 15/16 |
| Qwen2.5 L14 endpoint | 0.5208 | 0.5870 | 0.5351 | Failed | 16/16 |
| Qwen2.5 L14 continuation | 0.6057 | 0.3728 | 0.5550 | Failed | 13/16 |

Qwen3 endpoint is below the fixed 0.5 minimum and both Qwen3 metrics have rotated-control difference intervals crossing zero. Qwen2.5 endpoint does not outperform geometry; its continuation difference versus geometry has paired 90% interval [-0.027237, 0.429422], also crossing zero. Every rotated-control difference interval crosses zero. The descriptive 90% bound criterion passes in the first three rows and fails in the fourth. Sixteen final contexts cannot establish population coverage, and 13/16 does not by itself prove a population coverage rate below 90%.

Absolute prediction error and ordering remain separate. For Qwen3 ordinary PCA rank 8, continuation actual mean KL is 0.00194231, response prediction MAE is 0.00066085 and geometric prediction MAE is 0.00079105. Yet ordering the three same-size compact methods within contexts gives 23/48 correct untied pairs for response versus 28/48 for geometry. For Qwen2.5 rank 8 continuation, response gets 27/45 versus geometry 23/45, with three actual ties excluded. These pairs share sixteen contexts and are not independent trials. Neither lower forecast MAE nor a global correlation pooled across budgets establishes better representation selection at a fixed size.

## Scale coverage versus basis coverage

The new relative probe grids are:

- Qwen3: [0.0001, 0.00047026, 0.00221142, 0.01039938, 0.04890388].
- Qwen2.5: [0.0001, 0.00068230, 0.00465531, 0.03176313, 0.21671941].

No final projected energy exceeds the last probe. At rank 8, mean per-context projected-energy fractions below the first probe are about 0.0187% and 0.0128%, respectively. This addresses the old zero-anchor coverage issue for the measured components; it does not measure directions outside the span or prove predictive validity.

| Final compact-error population | Mean geometric energy in four-dimensional basis |
|---|---:|
| Qwen3 rank 4 | 47.99% |
| Qwen3 rank 8 | 6.00% |
| Qwen2.5 rank 4 | 56.97% |
| Qwen2.5 rank 8 | 5.65% |

Raw fitting-error SVD prioritizes large-norm errors by construction. Rank-4 methods contribute 88.68% and 89.64% of the compact error energy entering that SVD. The fitting basis covers 78.44% and 80.77% of pooled fitting error energy, while the finer rank-8 population is underrepresented. These observations identify a measurement-coverage limitation. They do not prove which omitted directions carry functional information or establish the cause of the forecasting results.

## Interpreting the rotation control

The control rotates coefficients inside the same four-dimensional span, retaining its context-dependent curves. It tests axis-specific information, not the importance of the whole span versus its complement or the value of context-sensitive gain. A true metric H = sP + t(I-P) is invariant under rotations within the projected span P and can still rank functional error differently from Euclidean geometry. Therefore strict success against this control is not necessary for every useful functional measurement. Failure here is not a universal negative result about finite sensitivity; actual isotropy is not inferred from a nonsignificant difference.

The registered gate remains unchanged. This distinction limits interpretation rather than changing a failed result into a pass.

## Decision and next bounded activity

No model/layer/metric pair enters the conditional weighted representation comparison. Its separately reserved base700 cases remain unconsumed, and its prepared work scripts are not promoted into the executed PoC. Retain the unweighted full/compact references and all previous mixed condensation results. Do not retrain on, or retune against, these consumed final values.

The next measurement design should balance the fitting-error covariance across current candidate size budgets, rather than letting larger raw errors dominate the shared basis. Keep the numerical operations generic: caller-supplied sample weights or normalized error rows before the existing SVD do not require task labels or answer knowledge. First assess training-only coverage per budget at the same direction/callback budget.

A fresh frozen validation should also separate context-wide sensitivity, span-versus-complement weighting and anisotropy within a span. Within-span rotation alone cannot identify all three. Keep same-budget ordering visible, retain geometry/unweighted controls, and evaluate actual representation consequences only after the relevant measurement criterion is validated. Any revised criterion must be declared before new final outcomes, not retrofitted to this result.

Production bypass, repeated approximation at every token, free-running behavior, broader contexts/models/backends, online learning and teacher/student transfer remain separate checkpoints. This run applies one boundary replacement and retains original-model FFNs thereafter. No original weights change, and no net inference speedup or total-model memory reduction is established.
