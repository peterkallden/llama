# Context-weighted compression from existing observations

This activity follows ADR 0009 and the request to compare behavior preservation at equal stored size. The user then requested reuse of existing data rather than another model test run. Accordingly, the implementation performs numerical fitting and offline diagnostics only. It does not execute a reference model, consume reserved base700 cases, repeat sensitivity measurements, or promote an approximation.

## Numerical responsibility

`sample_weighted_projection.py` accepts input/target matrices, strictly positive mean-one sample weights, a ridge penalty and an optional output rank. It minimizes weighted squared target error through weighted output PCA and weighted ridge regression. This is a fixed output-PCA projection plus regression, not a claim of globally optimal reduced-rank ridge. Full regression is a separate size reference. The caller owns centering and sample-weight estimation. No cases, answers, model identity, KL thresholds or task logic enter this primitive.

`context_compression.py` is the experimental adapter. It reuses fitting16 activation pairs and the balanced fitting response curves, using a single positive scalar weight for each context. At a shared relative perturbation radius, it averages signed directional KL curves and divides by absolute perturbation norm squared. The radius is the median relative whole-error norm of the six frozen compact candidates on fitting contexts, capped by the smallest last fitting radial knot. The floor is median-positive gain times 1e-4; weights then have mean one. Knot interpolation is in squared perturbation norm, consistent with the earlier response estimator. Below-first-knot interpolation is counted, not hidden. This proxy measures the observed span's radial average; it is not full-space Fisher trace.

Two context-weighting objectives are reported without final-based winner selection: direct output KL and mean KL at three reference-forced continuation steps. Their weights use fitting curves only. No ranking-superiority gate against another sensitivity estimator is required to run this representation comparison. This new fixed-radius weighting must not be presented as inheriting the old predictor's exact validation result.

All methods share the same fitting input/target means, scale, regularized bias, ridge penalty 0.01 and FP32 storage. Compact ranks 4 and 8 have exactly equal bytes across geometric and context-weighted alternatives. Full regression is compared separately. Geometric refitting must reproduce every FP32 parameter of the previously measured geometric controls exactly before measured control outcomes are reused. The context gains and any measurement machinery are offline training inputs and are not resident parameters required at inference.

## Evidence boundaries

Existing final base800 reference activations and sensitivity curves support computing new prediction errors and context-only KL forecasts without model execution. Those contexts informed the preceding measurement design discussion; the new offline evaluation is reused diagnostic data, not independent final validation after method adaptation. No labels enter weight fitting or numerical training.

The actual measured Pareto report from the previous sweep is retained separately. It includes ordinary PCA, earlier spatially weighted PCA/functional predictors and full baselines. Those older weighted methods are not relabeled as the new scalar context-weighted method.

New scalar-weighted representations have exact measured parameter bytes and exactly computed activation diagnostics. Their KL is **estimated**, not obtained from model outputs. In particular, changing weights on old KL values does not simulate the downstream behavior of a newly trained predictor. New forecasts are never mixed into the actual measured Pareto frontier, and new errors do not inherit old calibrated coverage guarantees. No automatic KL tolerance or selected winner is invented.

A future exact behavior comparison would require only executing the new replacement states downstream; existing reference captures and sensitivity profiles would not need to be collected again. That model execution is not performed in this activity.
