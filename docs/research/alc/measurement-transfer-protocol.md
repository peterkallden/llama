# Candidate-scale and trajectory measurement transfer

This fixed research sweep follows ADR 0006. It changes measurement, not the frozen candidate learners or original weights. No production approximation is activated.

## Population and partitions

Use all five new learner types from the preceding condensation sweep: full ordinary/weighted regression and compact ordinary PCA, weighted PCA and functional latent prediction at ranks 4 and 8. The two full candidates are shared across ranks, yielding eight distinct primary errors. Restrict model/layer scopes to Qwen3 L0 and Qwen2.5 L14, admitted by the earlier independent ranking gate. Do not select among candidates using the consumed final results.

Reuse the original sixteen fitting and twenty-four calibration reference captures with their roles preserved and hashes bound. They are historical fitting/calibration data, not a new independent efficacy sample. Register sixteen new final values at deterministic base 600 in the same eight authored families, balanced within each family, before any measurement. Verify that question strings are absent from every consumed partition. These are new values, not new semantic task families. Do not retune on final results.

## Fitting-only measurement design

Predict using the actual frozen FP32 candidate artifacts and calculate the applied float32 state replacement error. Build four orthonormal directions from the uncentered SVD of the six compact methods' fitting errors; fix each sign by its largest absolute coordinate. Full regression's almost-zero in-sample error must not determine the smallest probe radius.

For the compact fitting errors, collect absolute projected component norm ratios and whole-error norm ratios relative to each reference state. Pass two numerical observations to existing C++ scale discovery: the 10th percentile of positive component ratios and the maximum whole-error ratio. Use five logarithmic scales, expansion factor 2, lower numerical measurement limit 0.0001 and upper limit 1. These are measurement limits, not acceptable behavioral errors. Fix all bases/scales before profile measurement and report zero-anchor and outside-span coverage, rather than assuming every component is bracketed.

## Separate distributions across time

The generic C++ `measure_profiles` accepts a caller-bounded number of distribution frames per callback (one to four). Every signed perturbation returns separate logits at the patched endpoint and three original-reference-forced continuation steps. Compare each frame to its own unmodified reference. Never concatenate logit vectors into one softmax. Reference frames must replay exactly; the native adapter restores the immutable prefix and fixes original continuation tokens for every call.

Four directions and five signed scales require 42 callbacks per context, each containing four decode frames. This is 168 decode frames per profile before ordinary candidate-arm/reference setup. Profile budgets count callbacks and report the expansion explicitly. Normal `measure_profile` is a one-frame wrapper, preserving the existing path.

Fit and validate two separately keyed numerical metrics: endpoint KL, and the mean of per-step KL at continuation steps 1, 2 and 3. Averaging already computed per-frame KL responses is a mean divergence objective, not a flattened categorical distribution or the KL of full autoregressive sequence distributions. There is one state replacement followed by original-model FFNs; repeated approximation at each future token is outside this sweep. Diagnostic random and within-span mixed directions remain outside coefficient/margin fitting. Frozen candidate errors supply all eight primary observations in a context; the context remains the independent calibration/bootstrap unit.

## Frozen criteria

For each scope and metric, fit nonnegative curve/outside coefficients on fitting data only, then context-max underprediction margins on separate calibration data. Freeze every coefficient before calibration, every margin before final capture. Mean continuation curves and actual errors must use identical displacement vectors and knots.

Retain the preceding independent gate: at least 80% matched context coverage, native minimum twelve eligible contexts, response Spearman at least 0.5, better than both geometric and rotated-direction controls, and positive lower endpoints of paired-context bootstrap 90% rank-difference intervals against both controls (1000 resamples, seed 113, at least 900 defined). Eight correlated method errors in a context are never eight independent bootstrap units. Report point MAE and context upper-bound coverage separately; lower MAE than geometry is not required for ranking research. Target upper coverage is 90%.

Report results for all four scope/metric combinations, curve/component coverage, diagnostic errors, per-method predictions, logit changes, forced-choice outcomes, propagation and execution cost. A failed gate does not authorize retuning the final cases. Passing validates this frozen error population and authored context scope only; it is not permission for production promotion or a universal sensitivity theorem.

## Engineering verification

C++ tests compare multi-frame measurement to independent single-frame softmax calculations, check callback budgets and frame counts, and reject replay drift in a later frame. Python tests check complete per-frame records, measured KL equality, independent per-step aggregation and prompt disjointness. A retired-context GPU pilot checks exact legacy numeric output and four-frame checkpoint/identity behavior before the locked study. Source snapshots, binary/model/candidate/case/capture hashes and actual placement/KV settings accompany the result.

## Interpreting the within-span rotation control

The frozen rotation control mixes coefficients within the four-dimensional span while retaining measured directional curves. It tests axis-specific information inside that span. It does not randomize the observed span itself or remove context-dependent functional gain. For a metric H = s P + t(I-P), where P projects onto the measured span, any rotation within P leaves the quadratic metric unchanged. Such a metric can rank functional error differently from Euclidean geometry even though the rotation control ties the correct estimator. Therefore strict success against this control is not a necessary condition for every useful functional metric.

The registered gate and all decisions in this sweep remain unchanged. A failure limits this experiment's admission to the next weighted learner comparison; it is not a proof that finite functional measurement, isotropic subspace weighting or context-dependent calibration cannot work. Actual curve isotropy is not assumed from a nonsignificant difference. A later control or estimator design needs its own frozen validation.
