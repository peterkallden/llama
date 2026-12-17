# Finite-metric condensation protocol

This research experiment follows the independent calibration gate. Only model/layer scopes passing the frozen independent-direction ranking criterion may enter. The original weights remain frozen. No production inference approximation is activated.

## Fixed comparisons and partitions

All new learners use the same sixteen independent fitting endpoints from the measurement study. Inputs are centered and divided by their training RMS, then augmented with a constant coordinate. Residual targets share one training mean. Every input coefficient, including the constant coordinate, receives ridge penalty 0.01. No task labels enter fitting.

Evaluate compact ranks 4 and 8 without selecting a rank on final results. At each rank compare ordinary output PCA regression, finite-metric weighted output PCA regression, and fixed-decoder functional latent prediction. The latter uses context-specific optimal latent targets under the measured metric. Full ordinary and metric-weighted residual regression provide larger-capacity controls. Archived full regression and the existing rank-32 latent predictor remain historical references with different training data and budgets.

Ordinary output PCA regression and closed-form prediction of its fixed teacher codes are algebraically equivalent. They are counted as one method. A weighted fixed teacher with ordinary code regression is likewise counted once. The functional latent variant changes the code targets to the per-context optimal codes and uses the corresponding row-dependent latent metric; it is not merely renamed regression of the same codes. This is a fixed-teacher JEPA-inspired experiment, not an EMA encoder or general knowledge-transfer demonstration.

All learner parameters and choices must be locked before any reserved `condensation_final` capture. Those sixteen authored cases were registered separately before the preceding measurement study, are disjoint from all other partitions, and balance labels within each of eight task families. There is no final-outcome tuning.

## Finite metric

Use the existing fitting-only orthonormal error basis B. For each fitting context and basis direction, divide the sum of signed measured curve responses at the two primary fitting-error coefficients by the sum of their squared coefficients. Multiply by fitted response coefficient a. The complement receives fitted coefficient b. These are finite error-distribution weights; no infinitesimal Jacobian claim is made.

Floor positive definiteness at 0.0001 times the median positive fitting weight, including b when positive. Normalize the metric by its mean trace per state coordinate across fitting contexts. Retain the unnormalized floor and normalization in provenance. No evaluation responses determine these weights.

For row t, H_t = B^T diag(w_t) B + b(I - B^T B). Apply this without constructing a dense width-squared matrix. Metric-weighted full regression solves its commuting directional components separately. Weighted PCA uses the mean metric square root for its SVD and its inverse for decoding. With fixed decoder D, the functional teacher code is z_t = (D H_t D^T)^-1 D H_t y_t, and the predictor minimizes row-dependent latent quadratic error with metric D H_t D^T plus the same ridge penalty. Its sample-by-rank dual is checked through the normal-equation residual.

## Evidence and limits

Export all new learner parameters to FP32, reload them, and use FP32 prediction for measured arms. Count normalization, target mean, encoder, decoder and constant-coordinate coefficients. Compare compact methods only at identical parameter bytes. Report archive file size separately from resident parameter bytes. These are replacement-predictor sizes, not a measured reduction in total original-model memory.

The existing native state-sequence checkpoint runner measures actual logits, KL, authored forced-choice outcomes and three original-reference-forced continuation steps. Signed response profiling is disabled for this sweep. Capture/identity/replay checks must remain exact and actual model placement/KV settings must match discovery. Full original FFN computation remains present in shadow execution; neither timing nor memory establishes production speedup.

Report geometric error, downstream logit error, KL, forced-choice outcomes, propagation, effective prediction rank, train/final error, fitting runtime and stored bytes for every method, including negative results. Report paired-context intervals of mean KL differences descriptively; sixteen authored contexts do not establish population generality. Predictions outside the preceding measurement population do not inherit its calibrated bound. New learner errors are a changed population even if their norms lie in the same range.

The generic functions in `functional_condensation_math.py` accept matrices and metrics only. Fixed cases and external task scoring remain in the harness. Identity-metric reduction, inverse metric factors, weighted normal equations and distinct functional targets are checked without a model.
