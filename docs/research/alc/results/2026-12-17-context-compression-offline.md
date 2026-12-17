# Offline equal-budget context-weighted compression

No model execution or sensitivity remeasurement was performed. Existing fitting activations and finite-response curves train new scalar-context-weighted predictors; existing base800 final activations provide reused diagnostic errors and estimated KL. No claim of independent final validation is made after method design. Original model weights and production inference are unchanged. Reserved base700 cases remain unused.

## Newly fitted representations: exact sizes, activation errors and estimated KL

Geometric and context methods have identical rank, FP32 parameter bytes, input/target means, scale, regularized bias and ridge penalty 0.01. Endpoint and continuation context weights are separate fixed objectives; no winner is selected from these diagnostics. KL in this table is a forecast from existing radial response curves, not actual output from the new representation. All forecasts cover 16/16 contexts without extrapolation past the last radial knot. Lower forecast error or a better sensitivity model is not a prerequisite for useful compression.

| Model/layer | Budget | Method | Bytes | Reused-final activation MSE | Estimated endpoint KL | Estimated continuation KL |
|---|---|---|---:|---:|---:|---:|
| q3-gpu-L0 | full | geometry | 4206596 | 5.993505e-06 | 0.0015610688 | 0.0017160408 |
| q3-gpu-L0 | full | context_endpoint | 4206596 | 5.9927517e-06 | 0.0015610558 | 0.0017160225 |
| q3-gpu-L0 | full | context_continuation | 4206596 | 5.9928405e-06 | 0.0015610592 | 0.0017160316 |
| q3-gpu-L0 | r4 | geometry | 40980 | 1.4950004e-05 | 0.0016907487 | 0.0018517291 |
| q3-gpu-L0 | r4 | context_endpoint | 40980 | 2.0370531e-05 | 0.0017126929 | 0.0019200129 |
| q3-gpu-L0 | r4 | context_continuation | 40980 | 1.666963e-05 | 0.0016968458 | 0.0018605333 |
| q3-gpu-L0 | r8 | geometry | 73764 | 6.5167485e-06 | 0.0015640689 | 0.0017322458 |
| q3-gpu-L0 | r8 | context_endpoint | 73764 | 7.0148028e-06 | 0.0015715888 | 0.001733542 |
| q3-gpu-L0 | r8 | context_continuation | 73764 | 6.7044427e-06 | 0.0015697125 | 0.001727426 |
| q25-gpu-L14 | full | geometry | 9455620 | 0.0049626366 | 0.0017161499 | 0.0015722394 |
| q25-gpu-L14 | full | context_endpoint | 9455620 | 0.0049626265 | 0.0017161492 | 0.0015722374 |
| q25-gpu-L14 | full | context_continuation | 9455620 | 0.0049626414 | 0.0017161506 | 0.0015722399 |
| q25-gpu-L14 | r4 | geometry | 61460 | 0.013515846 | 0.003132285 | 0.0024494345 |
| q25-gpu-L14 | r4 | context_endpoint | 61460 | 0.015192135 | 0.0030765544 | 0.0024212649 |
| q25-gpu-L14 | r4 | context_continuation | 61460 | 0.013914 | 0.0030814844 | 0.0022927494 |
| q25-gpu-L14 | r8 | geometry | 110628 | 0.0057708493 | 0.0018116065 | 0.001656549 |
| q25-gpu-L14 | r8 | context_endpoint | 110628 | 0.0060806378 | 0.0018352677 | 0.0016884317 |
| q25-gpu-L14 | r8 | context_continuation | 110628 | 0.0057022901 | 0.0018078754 | 0.0016435996 |

## Paired differences at equal size

Negative values indicate smaller errors. These are descriptive differences on already observed contexts, not an acceptance test or an independent generalization claim.

| Scope/budget | Context objective | Activation MSE change | Estimated endpoint KL change | Estimated continuation KL change |
|---|---|---:|---:|---:|
| q3-gpu-L0:full | context_endpoint | -0.013% | -0.001% | -0.001% |
| q3-gpu-L0:full | context_continuation | -0.011% | -0.001% | -0.001% |
| q3-gpu-L0:r4 | context_endpoint | +36.258% | +1.298% | +3.688% |
| q3-gpu-L0:r4 | context_continuation | +11.503% | +0.361% | +0.475% |
| q3-gpu-L0:r8 | context_endpoint | +7.643% | +0.481% | +0.075% |
| q3-gpu-L0:r8 | context_continuation | +2.880% | +0.361% | -0.278% |
| q25-gpu-L14:full | context_endpoint | -0.000% | -0.000% | -0.000% |
| q25-gpu-L14:full | context_continuation | +0.000% | +0.000% | +0.000% |
| q25-gpu-L14:r4 | context_endpoint | +12.402% | -1.779% | -1.150% |
| q25-gpu-L14:r4 | context_continuation | +2.946% | -1.622% | -6.397% |
| q25-gpu-L14:r8 | context_endpoint | +5.368% | +1.306% | +1.925% |
| q25-gpu-L14:r8 | context_continuation | -1.188% | -0.206% | -0.782% |

## Existing measured behavior at equal size

These are actual native outputs from the completed previous sweep, not recomputed forecasts. Prior weighted PCA and functional latent methods used spatial functional weighting: they are **not** the new scalar context methods. Full baselines are separate size references. Accuracy is only the authored forced-choice endpoint result; identity is included separately in native reports.

| Model/layer | Frozen candidate | Bytes | Actual endpoint mean KL | Actual continuation mean KL | Actual choice accuracy | Actual Pareto member |
|---|---|---:|---:|---:|---:|---|
| q25-gpu-L14 | full_ridge | 9455620 | 0.0011745122 | 0.0020439318 | 68.75% | False |
| q25-gpu-L14 | functional_latent_r4 | 61460 | 0.0022802649 | 0.0020053861 | 62.50% | False |
| q25-gpu-L14 | functional_latent_r8 | 110628 | 0.0013292108 | 0.0019308752 | 62.50% | False |
| q25-gpu-L14 | pca_r4 | 61460 | 0.0024168035 | 0.0021506704 | 68.75% | False |
| q25-gpu-L14 | pca_r8 | 110628 | 0.00077315165 | 0.0017373276 | 68.75% | True |
| q25-gpu-L14 | weighted_full | 9455620 | 0.0011596652 | 0.0018239776 | 68.75% | False |
| q25-gpu-L14 | weighted_pca_r4 | 61460 | 0.0022707892 | 0.0019143387 | 62.50% | True |
| q25-gpu-L14 | weighted_pca_r8 | 110628 | 0.0011091147 | 0.0018549966 | 62.50% | False |
| q3-gpu-L0 | full_ridge | 4206596 | 0.0031746467 | 0.0017589617 | 68.75% | False |
| q3-gpu-L0 | functional_latent_r4 | 40980 | 0.002051799 | 0.0022950012 | 68.75% | True |
| q3-gpu-L0 | functional_latent_r8 | 73764 | 0.0030491439 | 0.0016874475 | 68.75% | True |
| q3-gpu-L0 | pca_r4 | 40980 | 0.0024163922 | 0.0020112514 | 68.75% | True |
| q3-gpu-L0 | pca_r8 | 73764 | 0.003372338 | 0.0018541197 | 68.75% | False |
| q3-gpu-L0 | weighted_full | 4206596 | 0.0031737057 | 0.0017968466 | 68.75% | False |
| q3-gpu-L0 | weighted_pca_r4 | 40980 | 0.0035824889 | 0.0020993792 | 68.75% | False |
| q3-gpu-L0 | weighted_pca_r8 | 73764 | 0.0020795304 | 0.001825123 | 68.75% | True |

## Forecast calibration reference

Even on an unchanged, measured geometric control, estimated and actual KL differ. These differences are shown to put forecast changes for new candidates in relation to directly observed estimator discrepancies. They are not rigorous uncertainty bounds on the new candidates.

| Scope/budget | Objective | Geometry forecast | Geometry actual | Signed forecast minus actual |
|---|---|---:|---:|---:|
| q3-gpu-L0:full | endpoint | 0.0015610688 | 0.0031746467 | -0.0016135779 |
| q3-gpu-L0:full | continuation | 0.0017160408 | 0.0017589617 | -4.2920907e-05 |
| q3-gpu-L0:r4 | endpoint | 0.0016907487 | 0.0024163922 | -0.00072564357 |
| q3-gpu-L0:r4 | continuation | 0.0018517291 | 0.0020112514 | -0.00015952229 |
| q3-gpu-L0:r8 | endpoint | 0.0015640689 | 0.003372338 | -0.0018082691 |
| q3-gpu-L0:r8 | continuation | 0.0017322458 | 0.0018541197 | -0.00012187391 |
| q25-gpu-L14:full | endpoint | 0.0017161499 | 0.0011745122 | +0.00054163775 |
| q25-gpu-L14:full | continuation | 0.0015722394 | 0.0020439318 | -0.00047169236 |
| q25-gpu-L14:r4 | endpoint | 0.003132285 | 0.0024168035 | +0.00071548145 |
| q25-gpu-L14:r4 | continuation | 0.0024494345 | 0.0021506704 | +0.00029876405 |
| q25-gpu-L14:r8 | endpoint | 0.0018116065 | 0.00077315165 | +0.0010384549 |
| q25-gpu-L14:r8 | continuation | 0.001656549 | 0.0017373276 | -8.077865e-05 |

## Interpretation

The offline compression study does not show consistent improvement from scalar context weighting. Qwen3 compact reconstruction errors increase for both weighting objectives at both ranks; Qwen2.5 continuation weighting slightly decreases rank8 reconstruction error while rank4 increases. The new representations are real saved FP32 artifacts, but their downstream outputs have not been executed.

For Qwen2.5 rank8, continuation weighting changes activation MSE from 0.0057708493 to 0.0057022901 (−1.188%). Forecast continuation KL changes from 0.0016565490 to 0.0016435996 (−0.782%, a decrease of 0.0000129494). The unchanged geometric control actually measured 0.0017373276 continuation KL, so its forecast discrepancy is approximately −0.0000808, about 6.24 times that predicted decrease. This relation does not prove that the new candidate fails; it explains why a forecast decrease alone is insufficient to claim an actual behavioral improvement.

Actual measured Pareto analysis is retained separately and replayed from native records. New forecast values are never inserted into that actual frontier. No behavior acceptance limits, automatic selected representation, guarantee from prior calibrated bounds, or production activation are added. To measure exact behavior for new artifacts later, only their replacement states would need downstream execution; reference captures and sensitivity profiles can remain reused.

The generic scalar-weighted projection uses numerical matrices only. Context weights are training-only inputs, not additional resident predictor parameters. The fitting radius, gain floor, normalization and all context weights are recorded. The fixed-radius gain is a new empirical training construction from the existing curves; it must not inherit the previous estimator’s exact validation guarantee. Endpoint/continuation weights span approximately 0.149–3.244 / 0.246–2.489 on Qwen3 and0.168–2.469 / 0.531–2.190 on Qwen2.5. No fitting context lies below its first radial knot.

Offline elapsed time was 84.798s. The numerical equation audit compares weighted ridge with its direct primal solution (maximum absolute difference 4.44e-16), checks unit-weight equivalence and a known weighted-PCA direction, and rejects invalid weights. Type checking of the two new files passes. Existing model tests and the whole test suite were not rerun. Source, input and parameter bindings were checked. Geometric refits reproduce all old FP32 parameters exactly and their activation MSE agrees with the native probe records.
