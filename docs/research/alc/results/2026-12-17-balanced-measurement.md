# Balanced-budget measurement and paired Pareto evaluation

The observation basis gives equal covariance trace to each compact parameter-byte budget. Frozen predictors, ranks, actual parameter bytes, scale grids and execution settings are unchanged. Raw and balanced designs use the same new sixteen final contexts; fitting and calibration retain their prior roles. All primary native output measurements and measured Pareto results are exactly identical between designs. This sweep changes the measurement method, not the representations.

## Predeclared estimator decisions

Prediction requires minimum matched coverage and rank plus a positive paired-context 90% rank-difference interval versus geometry. Span weighting additionally beats context_only; axis weighting additionally beats both span_isotropic and rotated. Context-only measures a radial response at the whole-error norm and contains no error-direction information. It is a context-gain proxy derived from the observed span, not a full-space Fisher trace. Absolute MAE, ordering and calibrated bounds are separate.

| Design / model / metric | Matched | Response rank | Span-isotropic rank | Context-only rank | Geometry rank | Rotated rank | Functional prediction admitted | Span admitted | Axis admitted |
|---|---:|---:|---:|---:|---:|---:|---|---|---|
| balanced:q3-gpu-L0:endpoint | 16/16 | 0.759623 | 0.767211 | 0.773609 | -0.0257799 | 0.628171 | response,span_isotropic,context_only | none | False |
| balanced:q3-gpu-L0:continuation | 16/16 | 0.469704 | 0.550053 | 0.529458 | 0.224317 | 0.379025 | span_isotropic,context_only | none | False |
| raw:q3-gpu-L0:endpoint | 16/16 | 0.449801 | 0.511123 | 0.768882 | -0.0257799 | 0.400146 | span_isotropic,context_only | none | False |
| raw:q3-gpu-L0:continuation | 16/16 | 0.434573 | 0.425446 | 0.549956 | 0.224317 | 0.355465 | context_only | none | False |
| balanced:q25-gpu-L14:endpoint | 16/16 | 0.434971 | 0.665423 | 0.649881 | 0.541602 | 0.563484 | span_isotropic | none | False |
| balanced:q25-gpu-L14:continuation | 16/16 | 0.772191 | 0.712026 | 0.790972 | 0.289422 | 0.766898 | response,span_isotropic,context_only | none | False |
| raw:q25-gpu-L14:endpoint | 16/16 | 0.378382 | 0.47493 | 0.651638 | 0.541602 | 0.340717 | none | none | False |
| raw:q25-gpu-L14:continuation | 16/16 | 0.659151 | 0.721411 | 0.775671 | 0.289422 | 0.767556 | response,span_isotropic,context_only | none | False |

## Coverage by budget

Fitting fractions in the next table are total projected energy divided by group energy. Final fractions are means of per-context fractions. These denominators differ; neither is functional importance.

| Scope | Basis | Budget bytes | Fitting group captured | Final mean captured | Final mean below first probe | Final mean above last probe |
|---|---|---:|---:|---:|---:|---:|
| q3-gpu-L0 | raw | 40980 | 84.77% | 49.69% | 0.00% | 0.00% |
| q3-gpu-L0 | raw | 73764 | 28.83% | 5.63% | 0.04% | 0.00% |
| q3-gpu-L0 | balanced | 40980 | 67.98% | 40.31% | 0.00% | 0.00% |
| q3-gpu-L0 | balanced | 73764 | 47.34% | 7.49% | 0.04% | 0.00% |
| q25-gpu-L14 | raw | 61460 | 87.53% | 56.65% | 0.00% | 0.00% |
| q25-gpu-L14 | raw | 110628 | 22.29% | 5.40% | 0.01% | 0.00% |
| q25-gpu-L14 | balanced | 61460 | 69.26% | 42.25% | 0.00% | 0.00% |
| q25-gpu-L14 | balanced | 110628 | 41.46% | 7.36% | 0.00% | 0.00% |

## Forecast error and equal-budget ordering

MAE uses common eligible contexts. Each context supplies three pair comparisons between equally sized PCA, weighted PCA and functional latent candidates. Actual ties and predicted ties are separate; global Spearman is not this within-budget ordering. These diagnostics do not replace the registered gates.

| Scope | Estimator | Matched MAE | Budget rank | Correct pairs | Wrong pairs | Predicted ties | Actual ties |
|---|---|---:|---:|---:|---:|---:|---:|
| balanced:q3-gpu-L0:endpoint | response | 0.00160842 | 4 | 20 | 28 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | response | 0.00160842 | 8 | 19 | 29 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | rotated | 0.00170143 | 4 | 21 | 27 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | rotated | 0.00170143 | 8 | 22 | 26 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | geometry | 0.00259658 | 4 | 17 | 31 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | geometry | 0.00259658 | 8 | 20 | 28 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | span_isotropic | 0.00159068 | 4 | 22 | 26 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | span_isotropic | 0.00159068 | 8 | 28 | 20 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | context_only | 0.00163742 | 4 | 20 | 28 | 0 | 0 |
| balanced:q3-gpu-L0:endpoint | context_only | 0.00163742 | 8 | 24 | 24 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | response | 0.000608385 | 4 | 28 | 20 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | response | 0.000608385 | 8 | 23 | 25 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | rotated | 0.000653017 | 4 | 23 | 25 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | rotated | 0.000653017 | 8 | 25 | 23 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | geometry | 0.00107544 | 4 | 28 | 20 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | geometry | 0.00107544 | 8 | 23 | 25 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | span_isotropic | 0.000544533 | 4 | 25 | 23 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | span_isotropic | 0.000544533 | 8 | 30 | 18 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | context_only | 0.000578572 | 4 | 28 | 20 | 0 | 0 |
| balanced:q3-gpu-L0:continuation | context_only | 0.000578572 | 8 | 25 | 23 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | response | 0.00133924 | 4 | 34 | 14 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | response | 0.00133924 | 8 | 20 | 28 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | rotated | 0.00156544 | 4 | 28 | 20 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | rotated | 0.00156544 | 8 | 26 | 22 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | geometry | 0.00111242 | 4 | 23 | 25 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | geometry | 0.00111242 | 8 | 29 | 19 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | span_isotropic | 0.00152154 | 4 | 25 | 23 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | span_isotropic | 0.00152154 | 8 | 25 | 23 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | context_only | 0.00136612 | 4 | 23 | 25 | 0 | 0 |
| balanced:q25-gpu-L14:endpoint | context_only | 0.00136612 | 8 | 29 | 19 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | response | 0.000711933 | 4 | 28 | 20 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | response | 0.000711933 | 8 | 24 | 24 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | rotated | 0.000731917 | 4 | 29 | 19 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | rotated | 0.000731917 | 8 | 25 | 23 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | geometry | 0.00112938 | 4 | 21 | 27 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | geometry | 0.00112938 | 8 | 22 | 26 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | span_isotropic | 0.000733679 | 4 | 23 | 25 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | span_isotropic | 0.000733679 | 8 | 25 | 23 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | context_only | 0.000700777 | 4 | 21 | 27 | 0 | 0 |
| balanced:q25-gpu-L14:continuation | context_only | 0.000700777 | 8 | 22 | 26 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | response | 0.00196802 | 4 | 21 | 27 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | response | 0.00196802 | 8 | 20 | 28 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | rotated | 0.00203606 | 4 | 21 | 27 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | rotated | 0.00203606 | 8 | 22 | 26 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | geometry | 0.00259658 | 4 | 17 | 31 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | geometry | 0.00259658 | 8 | 20 | 28 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | span_isotropic | 0.00188726 | 4 | 19 | 29 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | span_isotropic | 0.00188726 | 8 | 21 | 27 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | context_only | 0.00175806 | 4 | 17 | 31 | 0 | 0 |
| raw:q3-gpu-L0:endpoint | context_only | 0.00175806 | 8 | 28 | 20 | 0 | 0 |
| raw:q3-gpu-L0:continuation | response | 0.000747214 | 4 | 28 | 20 | 0 | 0 |
| raw:q3-gpu-L0:continuation | response | 0.000747214 | 8 | 25 | 23 | 0 | 0 |
| raw:q3-gpu-L0:continuation | rotated | 0.00069369 | 4 | 22 | 26 | 0 | 0 |
| raw:q3-gpu-L0:continuation | rotated | 0.00069369 | 8 | 27 | 21 | 0 | 0 |
| raw:q3-gpu-L0:continuation | geometry | 0.00107544 | 4 | 28 | 20 | 0 | 0 |
| raw:q3-gpu-L0:continuation | geometry | 0.00107544 | 8 | 23 | 25 | 0 | 0 |
| raw:q3-gpu-L0:continuation | span_isotropic | 0.000629551 | 4 | 27 | 21 | 0 | 0 |
| raw:q3-gpu-L0:continuation | span_isotropic | 0.000629551 | 8 | 20 | 28 | 0 | 0 |
| raw:q3-gpu-L0:continuation | context_only | 0.000524608 | 4 | 28 | 20 | 0 | 0 |
| raw:q3-gpu-L0:continuation | context_only | 0.000524608 | 8 | 27 | 21 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | response | 0.00117767 | 4 | 25 | 23 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | response | 0.00117767 | 8 | 26 | 22 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | rotated | 0.00118873 | 4 | 27 | 21 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | rotated | 0.00118873 | 8 | 19 | 29 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | geometry | 0.00111242 | 4 | 23 | 25 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | geometry | 0.00111242 | 8 | 29 | 19 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | span_isotropic | 0.000967286 | 4 | 26 | 22 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | span_isotropic | 0.000967286 | 8 | 31 | 17 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | context_only | 0.00120854 | 4 | 23 | 25 | 0 | 0 |
| raw:q25-gpu-L14:endpoint | context_only | 0.00120854 | 8 | 29 | 19 | 0 | 0 |
| raw:q25-gpu-L14:continuation | response | 0.00142429 | 4 | 22 | 26 | 0 | 0 |
| raw:q25-gpu-L14:continuation | response | 0.00142429 | 8 | 24 | 24 | 0 | 0 |
| raw:q25-gpu-L14:continuation | rotated | 0.000715855 | 4 | 27 | 21 | 0 | 0 |
| raw:q25-gpu-L14:continuation | rotated | 0.000715855 | 8 | 21 | 27 | 0 | 0 |
| raw:q25-gpu-L14:continuation | geometry | 0.00112938 | 4 | 21 | 27 | 0 | 0 |
| raw:q25-gpu-L14:continuation | geometry | 0.00112938 | 8 | 22 | 26 | 0 | 0 |
| raw:q25-gpu-L14:continuation | span_isotropic | 0.000741635 | 4 | 21 | 27 | 0 | 0 |
| raw:q25-gpu-L14:continuation | span_isotropic | 0.000741635 | 8 | 24 | 24 | 0 | 0 |
| raw:q25-gpu-L14:continuation | context_only | 0.000700514 | 4 | 21 | 27 | 0 | 0 |
| raw:q25-gpu-L14:continuation | context_only | 0.000700514 | 8 | 22 | 26 | 0 | 0 |

## Measured representation frontiers

The objectives are actual endpoint mean KL, actual continuation mean KL and FP32 parameter bytes. No acceptance policy was supplied: no representation is selected, and no default behavioral tolerance is invented. The same measured frontier is obtained with both observation bases.

| Scope | Candidate | Bytes | Endpoint mean KL | Continuation mean KL | Endpoint max KL | Continuation step max KL | Choice accuracy | Pareto member |
|---|---|---:|---:|---:|---:|---:|---:|---|
| q25-gpu-L14 | full_ridge | 9455620 | 0.00117451 | 0.00204393 | 0.00736404 | 0.0131181 | 68.75% | False |
| q25-gpu-L14 | functional_latent_r4 | 61460 | 0.00228026 | 0.00200539 | 0.00672386 | 0.0138475 | 62.50% | False |
| q25-gpu-L14 | functional_latent_r8 | 110628 | 0.00132921 | 0.00193088 | 0.00591272 | 0.00958662 | 62.50% | False |
| q25-gpu-L14 | pca_r4 | 61460 | 0.0024168 | 0.00215067 | 0.0116536 | 0.011707 | 68.75% | False |
| q25-gpu-L14 | pca_r8 | 110628 | 0.000773152 | 0.00173733 | 0.00244376 | 0.0075375 | 68.75% | True |
| q25-gpu-L14 | weighted_full | 9455620 | 0.00115967 | 0.00182398 | 0.00798943 | 0.0109582 | 68.75% | False |
| q25-gpu-L14 | weighted_pca_r4 | 61460 | 0.00227079 | 0.00191434 | 0.00680855 | 0.0117827 | 62.50% | True |
| q25-gpu-L14 | weighted_pca_r8 | 110628 | 0.00110911 | 0.001855 | 0.00464119 | 0.0110336 | 62.50% | False |
| q3-gpu-L0 | full_ridge | 4206596 | 0.00317465 | 0.00175896 | 0.0255488 | 0.00682565 | 68.75% | False |
| q3-gpu-L0 | functional_latent_r4 | 40980 | 0.0020518 | 0.002295 | 0.00541484 | 0.00810466 | 68.75% | True |
| q3-gpu-L0 | functional_latent_r8 | 73764 | 0.00304914 | 0.00168745 | 0.0221479 | 0.00523236 | 68.75% | True |
| q3-gpu-L0 | pca_r4 | 40980 | 0.00241639 | 0.00201125 | 0.00657299 | 0.00667055 | 68.75% | True |
| q3-gpu-L0 | pca_r8 | 73764 | 0.00337234 | 0.00185412 | 0.0181598 | 0.00935726 | 68.75% | False |
| q3-gpu-L0 | weighted_full | 4206596 | 0.00317371 | 0.00179685 | 0.0255488 | 0.00682565 | 68.75% | False |
| q3-gpu-L0 | weighted_pca_r4 | 40980 | 0.00358249 | 0.00209938 | 0.0190654 | 0.00926746 | 68.75% | False |
| q3-gpu-L0 | weighted_pca_r8 | 73764 | 0.00207953 | 0.00182512 | 0.0104914 | 0.00584501 | 68.75% | True |

## Scope and reproducibility

New work: 144 state profiles, 576 distribution-frame profiles, 6048 callbacks and 24192 profile decode frames. Reused work: 80 old raw fitting/calibration state profiles; their original runtime is not counted as new work. New native elapsed time sums to 3902.406 s. Full pipeline timing and peak process RSS are in the GNU time log. Original model loading and reference work are included; this is not inference overhead of a deployed estimator.

All checkpoint replay, identity arms and paired primary outputs match exactly. Source, binary, candidate, case, basis and early-run project-library hashes are rechecked. Coefficients and margins remain locked. The raw three legacy estimators reproduce their prior fitting/calibration coefficients and margins exactly. The new synthetic test demonstrates why failing a within-span rotation test does not alone reject an isotropic but functionally useful subspace metric.

A single boundary replacement is followed by original-model execution. Continuation uses three reference-forced tokens; it does not measure free-running dialogue, repeated bypass at every token, new agent capabilities or overall model improvement. Sixteen authored final cases cover the same eight families, not a population-wide guarantee. Response/span-isotropic have two fitted feature coefficients; geometry/context-only have one active coefficient. The context control is an empirical comparator, not a causal decomposition theorem.

Original model weights and all representation predictors remain frozen. No production approximation is activated. All bound coverage, per-candidate errors, measured logit metrics, native profiles and decision intervals remain available in the results JSON and validation records.


## Meaning of the research thresholds

The study author chose minimum rank 0.5, at least 12 contexts, 80% eligible-context coverage and a positive lower endpoint of a paired 90% bootstrap interval before this sweep. These are operational research choices, not user-approved compression tolerances or mathematically necessary constants. The bootstrap uses 1000 context resamples and seed 113. No correction for multiple comparisons or population-wide guarantee is claimed.

Beating context_only is required only to claim incremental value from spatial/span information. It is not required for a useful scalar sensitivity metric or a compact representation. Failure of that comparison does not block compression generally. An isotropic context-weighted metric can itself be useful and remains a legitimate simple comparator. The actual compression question is parameter size versus measured behavior, evaluated independently of these forecast-admission labels.

The numerical upper-bound target is 90% complete-context coverage, separate from ranking and from acceptance limits on actual KL. A context is covered only when its required errors are covered. This small held-out check is descriptive.

| Scope | Estimator | Upper-bound context coverage | Reaches 90% |
|---|---|---:|---|
| balanced:q3-gpu-L0:endpoint | response | 87.50% | False |
| balanced:q3-gpu-L0:endpoint | rotated | 81.25% | False |
| balanced:q3-gpu-L0:endpoint | geometry | 87.50% | False |
| balanced:q3-gpu-L0:endpoint | span_isotropic | 87.50% | False |
| balanced:q3-gpu-L0:endpoint | context_only | 87.50% | False |
| balanced:q3-gpu-L0:continuation | response | 87.50% | False |
| balanced:q3-gpu-L0:continuation | rotated | 100.00% | True |
| balanced:q3-gpu-L0:continuation | geometry | 100.00% | True |
| balanced:q3-gpu-L0:continuation | span_isotropic | 100.00% | True |
| balanced:q3-gpu-L0:continuation | context_only | 100.00% | True |
| balanced:q25-gpu-L14:endpoint | response | 100.00% | True |
| balanced:q25-gpu-L14:endpoint | rotated | 100.00% | True |
| balanced:q25-gpu-L14:endpoint | geometry | 100.00% | True |
| balanced:q25-gpu-L14:endpoint | span_isotropic | 100.00% | True |
| balanced:q25-gpu-L14:endpoint | context_only | 100.00% | True |
| balanced:q25-gpu-L14:continuation | response | 75.00% | False |
| balanced:q25-gpu-L14:continuation | rotated | 75.00% | False |
| balanced:q25-gpu-L14:continuation | geometry | 87.50% | False |
| balanced:q25-gpu-L14:continuation | span_isotropic | 87.50% | False |
| balanced:q25-gpu-L14:continuation | context_only | 75.00% | False |
| raw:q3-gpu-L0:endpoint | response | 87.50% | False |
| raw:q3-gpu-L0:endpoint | rotated | 87.50% | False |
| raw:q3-gpu-L0:endpoint | geometry | 87.50% | False |
| raw:q3-gpu-L0:endpoint | span_isotropic | 81.25% | False |
| raw:q3-gpu-L0:endpoint | context_only | 87.50% | False |
| raw:q3-gpu-L0:continuation | response | 100.00% | True |
| raw:q3-gpu-L0:continuation | rotated | 87.50% | False |
| raw:q3-gpu-L0:continuation | geometry | 100.00% | True |
| raw:q3-gpu-L0:continuation | span_isotropic | 100.00% | True |
| raw:q3-gpu-L0:continuation | context_only | 100.00% | True |
| raw:q25-gpu-L14:endpoint | response | 100.00% | True |
| raw:q25-gpu-L14:endpoint | rotated | 100.00% | True |
| raw:q25-gpu-L14:endpoint | geometry | 100.00% | True |
| raw:q25-gpu-L14:endpoint | span_isotropic | 100.00% | True |
| raw:q25-gpu-L14:endpoint | context_only | 100.00% | True |
| raw:q25-gpu-L14:continuation | response | 87.50% | False |
| raw:q25-gpu-L14:continuation | rotated | 75.00% | False |
| raw:q25-gpu-L14:continuation | geometry | 87.50% | False |
| raw:q25-gpu-L14:continuation | span_isotropic | 81.25% | False |
| raw:q25-gpu-L14:continuation | context_only | 75.00% | False |