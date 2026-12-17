# ADR 0009: Equal-budget observation basis and separate predictive questions

Status: experiment complete; no production activation or new representation training.

## Decision and scope

The [registered protocol](../balanced-measurement-protocol.md) and [results](../results/2026-12-17-balanced-measurement.md) compare equal-trace covariance grouping by actual compact parameter bytes against raw error SVD. The core accepts numerical matrices only. Frozen original weights, eight predictor artifacts, scales and execution settings are preserved. All coefficients/margins are locked before final base800 capture. Sixteen fitting and twenty-four calibration contexts retain their previous roles; final sixteen values are new within the same eight authored families.

The sweep completed 144 new state profiles and reused 80 old raw fitting/calibration profiles. Each new profile measures four output frames, with 42 callbacks and 168 profile decode frames. New totals are 6,048 callbacks and 24,192 profile decode frames; wall time is 1:15:29 and peak process RSS 2,188,936 KiB. Checkpoint/replay identity and every primary candidate comparison match exactly between observation designs. Measured Pareto reports are identical between designs, as required for frozen predictors.

## Observations

The rank-8 mean fraction of final error energy in the four-direction basis rises from 5.63% to 7.49% for Qwen3 L0 and from 5.40% to 7.36% for Qwen2.5 L14. Rank-4 coverage falls from 49.69% to 40.31% and from 56.65% to 42.25%, respectively. Equal fitting weight is implemented; broad held-out span coverage is not established.

On the exact same final contexts, response-estimator Spearman changes as follows:

| Scope | Raw basis | Balanced basis |
|---|---:|---:|
| Qwen3 L0 endpoint | 0.449801 | 0.759623 |
| Qwen3 L0 three-token continuation | 0.434573 | 0.469704 |
| Qwen2.5 L14 endpoint | 0.378382 | 0.434971 |
| Qwen2.5 L14 three-token continuation | 0.659151 | 0.772191 |

These are observed differences, not a separately tested confidence claim that balancing always improves prediction. All eight design/model/objective groups have 16/16 common eligible contexts. For the balanced design, the isotropic span estimator passes the registered comparison against geometry on all four objectives. The response estimator passes that comparison on Qwen3 endpoint and Qwen2.5 continuation. Context-only passes on three of four objectives. No spatial estimator establishes an incremental advantage against context-only under the registered paired interval rule; no axis-specific admission passes.

The last observation does **not** make a scalar sensitivity metric or compression invalid. It addresses whether additional spatial information is justified. For example, Qwen3 continuation isotropic-span Spearman is 0.550053 versus context-only 0.529458 and geometry 0.224317. The isotropic-minus-context interval is [-0.055316, 0.125463], whereas isotropic-minus-geometry is [0.097824, 0.517541]. Isotropic-span MAE is 0.000544533 versus geometry 0.001075442; both cover 16/16 contexts with their calibrated upper bound. Qwen3 endpoint bounds cover only 14/16; Qwen2.5 continuation covers 12/16 for response/context-only and 14/16 for isotropic span. Forecast ranking, absolute error and upper-bound reliability are different observations.

The measured frontier on these final contexts is:

- Qwen3 L0: functional latent rank4, PCA rank4, functional latent rank8 and weighted PCA rank8; sizes 40,980 or 73,764 FP32 parameter bytes.
- Qwen2.5 L14: weighted PCA rank4 and ordinary PCA rank8; sizes 61,460 or 110,628 bytes.

These fronts use size, actual endpoint mean KL and actual continuation mean KL. Task accuracy/max-error objectives can give different fronts. No acceptance policy was supplied, so no winner is selected. Prior example KL limits are not default tolerances. The old candidates are measured again, not retrained; this is not a new compression algorithm result.

## Meaning of the thresholds

The study author predeclared rank >=0.5, at least 12 contexts, >=80% matched coverage and a positive lower endpoint of a paired 90% bootstrap interval with 1000 whole-context resamples. These are research choices, not user-approved behavioral limits or necessary mathematical constants. The upper-bound target is separately 90% complete-context coverage. No universal or multiple-comparison guarantee is claimed.

Beating geometry addresses usefulness of functional prediction. Beating context-only addresses incremental spatial information. Beating isotropic/rotated controls addresses axis information. None of the latter controls is a general requirement for successful compression. An isotropic but functionally useful metric must not be rejected merely for being rotation invariant. The implementation includes a synthetic counterexample test for that distinction.

## Next bounded activity

Keep ordinary full/compact regression references and the simplest context-sensitive metric in the next fixed-budget representation comparison. Evaluate actual size versus measured endpoint/continuation behavior; spatial complexity needs evidence for its own additional claim, not as a prerequisite for compression. Freeze the objective, coefficients and any acceptance limits before independently evaluating newly trained representations. Current final observations can guide design but cannot become an untouched holdout after adaptation. The separately reserved base700 cases remain unused by this sweep.

Do not infer production bypass safety from predictive rank, change original weights, adopt example KL thresholds silently, or claim a representation improved because its forecast improved. Broader tasks/models/layers/backends, free-running error accumulation and inference cost remain open research questions.
