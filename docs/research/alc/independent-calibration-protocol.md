# Independent-direction native calibration study

Status: protocol specified before fresh captures. This continues the [generic C++ calibration implementation](functional-calibration.md) and [decision 0004](decisions/0004-scale-aware-measurement.md). Numerical primitives remain independent of tasks and expected answers. No original weights or production inference paths change.

## Native integration and controls

The existing functional executable receives an explicit response-profile request. It invokes `alc::measure_profile` with a callback that restores the existing immutable sequence checkpoint, applies the existing boundary replacement and executes the original model. It uses the same patch application and layer-input check as ordinary experimental arms. The reference/identity must agree exactly with the unmodified original reference. `alc::project_error` computes observations from actual submitted float32 states in double precision. This is a real callback execution, not reconstruction of a profile from prior reports.

The optional branch has a separate declared budget of at most 66 reference calls per context. Four basis directions and five signed scales use 42 calls including two reference evaluations. Existing twelve-arm, context, checkpoint and input bounds remain in force. The old branch remains the default. Before registration, check old numeric records on retired fixtures and pilot the new branch on retired contexts; fresh final cases must not debug the implementation.

## Partitions and frozen choices

Eight fixed authored families cover addition, exact copying, a Python product, list maximum, a conditional, table lookup, sorting and set exclusion. There are 8 discovery contexts, 16 fitting contexts, 24 uncertainty-calibration contexts and 16 untouched evaluation contexts. A further 16 contexts are reserved for a possible later condensation experiment. Prompts are disjoint, and answer positions are balanced overall and within each even-sized family partition. These remain small authored domains; no broad agent-capability claim follows.

The original unweighted full-ridge and rank-32 compact baseline parameters stay frozen and are not selected on these contexts. Discovery uses only reference error norms. The C++ discovery primitive selects five logarithmic scales with extent factor 1.5 and explicit measurement limits [0.005, 1.0]. The actual maximum scale determines the supported relative-error domain; it is not an allowed behavioral-error threshold.

For each model/layer, form the matrix of actual full-ridge/compact error vectors on fitting contexts only. Take the first four right singular vectors without centering and canonicalize signs. Require four independent directions. Neither uncertainty-calibration nor final errors choose the basis. In particular, do not supply a final error as a probe axis. Publish singular values, basis energy coverage and basis hashes. Bases and scale grids are locked for all scopes before fitting functional responses and before uncertainty-calibration captures.

Fit nonnegative response/outside coefficients on the 16 fitting contexts only. Lock all coefficients before uncertainty-calibration capture. Use the maximum underprediction across the two primary approximation errors in each of 24 calibration contexts to fit the 90%-target one-sided context margin. Lock all margins before any final capture. Validation may change validity reports, never coefficients, directions, scales or margins.

Primary models are Qwen3 0.6B Q8_0 and Qwen2.5 1.5B Q4_K_M at observed FFN layers 0 and 14, GPU automatic fitting, eight threads, context 128 and F16 K/V storage. Actual device placement and numerical configuration must match discovery, fitting, calibration and evaluation. Use horizon zero during fitting/calibration and three original-reference-forced continuation tokens during final evaluation. All model processes run serially.

## Comparisons and independent diagnostics

Compare the response estimator with (1) a separately fitted geometric error model and (2) a fixed seed-29 orthogonal coefficient rotation inside the measured span, fitted with the same two-coefficient objective. Rotation is an orientation control, not a fully probed random state-space metric. Numeric contexts enter C++; labels are confined to external task scoring.

Primary calibration and evaluation use the actual full-ridge and compact errors. Additional dense random errors of matched norm, random mixtures inside the fitting basis and single-axis between-knot midpoint perturbations are recorded as unfitted diagnostics. Seed derivation uses a full identity hash, not a truncated scenario prefix. Midpoint raw curve error measures interpolation; mixture error also exposes non-additive interactions. Do not silently include diagnostic errors in primary fitting or uncertainty calibration.

Report complete native curves and observations, relative/outside-span coverage, conditional and matched coverage, prediction MAE, ordering, one-sided bound coverage, continuation KL/logit effects, runtime and memory. Preserve abstentions and failed controls. Both primary errors remain paired within each context for uncertainty and bootstrap calculations.

## Predeclared scope decisions

For each model/layer, the independent ranking criterion requires matched context coverage >= 0.8, at least 12 eligible validation contexts, Spearman correlation >= 0.5 and correlation greater than both controls. In addition, the lower endpoint of the paired-context bootstrap 90% interval for the correlation difference must exceed zero against each control (1,000 resamples, seed 113; at least 900 defined rank differences). This is a bounded descriptive criterion, not a population guarantee or a multiple-comparison-adjusted claim.

Magnitude validation is separate: the calibrated context upper bound must cover >=90% of eligible final contexts with domain coverage >=0.8. Lower absolute prediction MAE than geometry is not a requirement for ranking-based research. MAE and uncertainty remain visible; an upper-bound criterion is not a claim of accurate point prediction.

Only scopes passing the independent ranking criterion may proceed to sensitivity-weighted condensation. Any such follow-up must use the separately reserved condensation-final cases, compare equal compact parameter/storage budgets and keep full residual regression as a separate quality reference. If no scope passes, retain the unweighted reference and record the negative result. Do not weaken the criterion after final results or activate production approximations.
