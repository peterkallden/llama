# Validate functional sensitivity before weighted condensation

Status: accepted research sequencing decision, 2026-12-16. The measurement implementation is described in the [sensitivity protocol](../sensitivity-protocol.md); completion and findings require separate run evidence. This decision alone is not experimental evidence.

## Observations and limits

The completed [residual conditioning follow-up](../results/2026-12-16-residual-conditioning.md) reduced calibration vector error without consistently reducing held-out functional KL. Full residual regression remains the strongest tested functional baseline. This supports investigating a mismatch between geometric and functional objectives; it does not prove that sensitivity weighting will resolve it.

FlyDelta already implements symmetric applied-coordinate probes, bounded low-rank bases, regularized local proposals and matched-budget control/treatment runs. Its coefficient sensitivity observable is a teacher-forced decision margin. Its layer-discovery `fisher_score` is a separation-over-projected-spread statistic, not output-distribution Fisher curvature. Neither component is an existing functional condensation learner.

Historical model logs expose an evidence limitation before algorithm efficacy can be assessed. The 2026-10-14 `deep-on` and `tfo-on` rank-sweep logs report one direction per behavior group and `deep_search_executed=no`. The later `deep-tfo-ab/coordinate-off-final` log reports rank-2/4 unavailable due to insufficient independent evidence, while a forced rank-1 search executes. Do not equate an evidence-admitted rank of zero with a mathematically zero activation space, or an unexecuted search with a failed algorithm. These logs are under `/home/prbm/llama-agent-smokes/factorized-20261014/`; they are historical observations, not current-run verification.

The adjacent recirculation mask diagnostic documents sensitivity selection improving one of three cases, with a random control having a larger positive mean. This was a reused-fixture diagnostic, separate from the FlyDelta coefficient sensitivity experiment. It does not establish selector superiority or independent generalization. See `pocs/agent/recirculation/README.md`, component mask results.

FlyDelta also documents that model-forward and teacher-scoring costs dominated sparse/factorized overlay differences on the tested GPU. Compact parameter storage alone did not establish net speedup.

The current FlyDelta proposal path excludes unavailable, unapplied, harmed and safety-limited measurements and requires symmetric applied pairs. This can prevent a proposal. That is a code-level possibility, not a verified historical root cause for a completed sensitivity comparison. Preserve runtime safety and promotion rules; do not silently reuse intervention-admission filtering as an unbiased sensitivity sampling policy.

## Decision

First establish that a bounded sensitivity estimator predicts actual downstream distribution error on new contexts and perturbations. Only then use it to train weighted condensation. Keep the unweighted regression controls and report negative results. No neural-capacity increase or production activation follows from this decision.

## Next experimental checkpoint

1. Audit available observations by scenario/context, capture identity, numerical rank and conditioning. Distinguish sample count, independent directions and learning eligibility. Define discovery, training, calibration and new held-out task/context identities separately.
2. Extend the existing ALC reference-continuation probe to retain useful directional logit information. Reuse matched applied-dose checks, isolated reference state and bounded probe waves. Respect current arm/budget limits rather than implicitly expanding them. Probe multiple directions and radii; keep estimation and expensive validation outside inference.
3. Implement a task-independent local distribution metric. For reference probabilities p and logit Jacobian J, use H = J^T (diag(p) - p p^T) J or an explicitly labeled approximation. A coefficient-space metric is restricted to its probe span; it is not a full-state sensitivity estimate. At the reference, the first derivative of KL is zero: central differences of scalar KL alone are not a first-order logit sensitivity estimator. Use directional logit differences with the softmax metric, or validated second-order KL measurements.
4. On calibration data, test radius stability and select estimator settings. On untouched contexts, compare predicted versus measured KL for independent directions and actual residual-prediction errors, including errors outside the fitted span. Compare against geometric-error-only and random/isotropic controls. Predeclare settings, budgets, failure criteria and analysis before final evaluation; task answers are used only for external scoring.
5. Proceed to sensitivity-weighted dimensionality reduction/regression only if this measurement stage supplies useful held-out evidence. Keep parameter/rank-matched compact baselines, with full residual regression as a separate quality reference. If the estimator fails, record its coverage, locality, conditioning and cost limitations before changing the learner.

Generic numerical code receives vectors, matrices and distributions, never task identities, expected answers or benchmark routing. Adapter code owns model/capture compatibility. Experiment code owns fixed cases, partitions and scoring. Exploration does not grant retention, learning credit or production activation.

## Evidence required at the checkpoint

Report complete/excluded probe coverage and reasons, independent direction count, rank/conditioning, finite-difference radius agreement, held-out metric prediction error and ordering, actual KL/logit effects across continuation steps, scenario-level uncertainty, runtime and memory cost. Preserve per-case results so a positive mean cannot hide widespread regressions. Establish quantitative criteria during discovery/calibration; do not invent a favorable threshold after viewing final results.

This checkpoint tests whether the measurement is useful. It does not yet demonstrate successful functional condensation, online knowledge consolidation or model-to-model transfer.
