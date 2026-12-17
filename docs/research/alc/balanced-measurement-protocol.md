# Equal-budget observation basis and paired Pareto sweep

This fixed measurement experiment follows ADR 0007 and Pareto selection ADR 0008. Candidate predictors and original model weights remain frozen. No learner is trained or production inference approximation activated.

## One changed basis-design variable

Compare the previous raw-error SVD basis with a four-direction equal-budget covariance basis. The generic `balanced_group_basis` accepts numerical matrices only and computes the leading right singular vectors of stacked normalized groups:

C = mean_g(E_g^T E_g / ||E_g||_F^2).

The caller groups the six compact fitting-error populations by actual stored parameter bytes. Each budget receives half the total covariance trace. Row norms and relative context contributions within a budget remain intact; there is no per-row unit normalization or task-label weighting. Scaling or repeating a complete group does not change its normalized covariance. Exact zero groups, invalid matrices and collapsed requested rank fail rather than invent directions. SVD uses stacked matrices, without constructing a dense width-squared covariance.

Equal trace does not require equal captured energy at a limited rank. Both the original pooled geometric coverage and equal-budget/per-budget coverage are reported. Group normalization uses numerical scaling to avoid overflow/underflow; signs are canonicalized by the largest coordinate.

Keep the **same five candidate-derived perturbation scales** as the previous raw-basis design. The basis is the changed design variable. Freeze both bases and their common grid before new measurement. The previously frozen eight candidate artifacts, fitting16/calibration24 cases, four token frames, 42 callbacks per profile and native execution conditions are preserved.

## Paired data and reference execution

Reuse the recorded raw-basis fitting and calibration profiles, verifying their producer receipts and exact C++ binary identity. Refit numerical calibration from these unchanged numeric profiles and require exact reproduction of the legacy raw coefficients/margins. New radial controls also fit only these fitting/calibration observations. Metadata keys are rebound to this experiment; measured responses/projections are not altered.

Measure the balanced basis on fitting16/calibration24, then freeze all coefficients and margins for every design/model/metric before any new final capture. Register sixteen final values at deterministic base800 in the same eight authored families. They are disjoint from the five initial fixture partitions, consumed base600 values and separately reserved base700 values. The base700 representation comparison remains unused. No tuning on final outcomes.

Capture final reference activations once per model. Measure both bases on these exact same final contexts, balanced first then raw, in serial GPU processes. Require every primary candidate/identity comparison at every token step to match numerically between designs. This sweep changes sensitivity observations, not the underlying candidate behavior. Paired primary-output disagreement invalidates the comparison rather than being credited as a compression improvement.

New native work: 112 balanced profiles plus 32 raw final profiles, 144 profiles total; 80 earlier raw fitting/calibration profiles are reused. Every profile returns four separately normalized output distributions, requiring 42 callbacks and 168 profile decode frames. Only one state is replaced, followed by original-model FFNs under original-reference-forced tokens. This is neither free-running generation nor repeated approximation at each future token.

## Separate functional questions and controls

Fit the existing two-feature nonnegative numerical calibrator independently for endpoint KL and mean per-step KL at continuation steps 1–3. The controls are:

| Method | Observation feature | Spatial information |
|---|---|---|
| `response` | Sum signed directional curve responses plus outside-span squared error | Per-axis and span/complement |
| `rotated` | Original coefficient-rotation control | Same span/context curves; wrong axis coefficients |
| `geometry` | Whole-error squared norm | Global scalar geometric control |
| `span_isotropic` | Mean signed/axis response curve at projected error norm, plus outside-span squared error | Span/complement, no axis preference |
| `context_only` | The same mean response curve at whole-error norm | Context-dependent gain proxy, no error direction/span membership |

Radial controls use minimum common actual-amplitude knots and interpolate each measured curve there before averaging, without extrapolating the last knot. Positive/negative curves are then identical. They preserve total geometric error norm. The context-only proxy is derived from the observed span; it is not a measurement of full-space Fisher trace. Geometry/context-only have one active scale parameter; response/span controls have two. Comparisons are predictive method tests, not proofs identifying a unique physical cause.

Predeclare three different admission questions, rather than treating within-span rotation as necessary for every useful metric:

1. Functional prediction: at least twelve eligible matched contexts, at least 80% matched coverage, Spearman at least 0.5 and positive lower endpoint of paired-context bootstrap 90% rank-difference interval versus geometry. Report response, span-isotropic and context-only separately.
2. Span weighting: response or span-isotropic must additionally outperform context-only under the same interval rule.
3. Axis weighting: response must additionally outperform span-isotropic and rotated coefficients.

Use 1000 complete-context resamples, seed113, at least900 defined correlations. Eight correlated errors per context remain one bootstrap unit. Compare all five methods on common eligible contexts. Keep the old response-versus-geometry-and-rotated gate separately, unchanged, for historical comparison. Upper-bound coverage is a separate numerical criterion. These are descriptive authored-sample gates, not population or multiple-comparison guarantees. No method is selected or refitted from final scores.

## Pareto evaluation

Use the generic Pareto adapter on measured primary outputs, parameter hashes/bytes and complete contexts. Both bases must yield the **identical actual Pareto report** because the predictors are frozen. The main run omits acceptance limits unless an explicit `--selection-policy` is supplied and snapshotted before capture; omission means frontier only. The previous example thresholds are not silently adopted. No sensitivity forecast is substituted for actual KL in selection, and no selected artifact is activated.

Report geometry, per-budget span/range coverage, per-method/per-budget ranking, actual KL/logit/task/propagation values, matched coverage, uncertainty intervals, admission classes, raw-versus-balanced comparisons, parameter bytes and reference cost. Retain all negative outcomes and all source/binary/model/candidate/case/observation bindings. Later representation experiments require a separately locked protocol and unconsumed final data.
