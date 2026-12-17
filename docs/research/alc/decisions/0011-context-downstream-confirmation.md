# ADR 0011: Actual downstream confirmation of frozen context-weighted predictors

Status: measured comparison complete; no production activation.

## Scope and integrity

Following explicit user authorization, the [registered protocol](../context-downstream-protocol.md) evaluates all eighteen saved offline geometric/scalar-context predictors. Existing base800 reference captures, sixteen contexts per model, and the original frozen model weights are reused. No learner is refitted; no sensitivity profile or new activation capture is collected. Native downstream execution still performs its own reference/replay controls. These are existing diagnostic contexts, not a new independent generalization test. Reserved base700 cases remain unused.

Both serial GPU runs complete successfully. All geometric full/rank4/rank8 and identity comparison rows at all four steps exactly reproduce the cached native measurements. There are 1,280 candidate/token comparisons, 32 checkpoint checks and 32 replay checks. Pipeline wall time is 5:47.30; peak process RSS is 1,203,928 KiB. Original source/binary/model/artifact/case/capture bindings and shared-library hashes are rechecked. Harness type checking and independent measured-Pareto replay pass. No C++ modification or rebuild was needed.

## Observed behavior at equal bytes

The [full results](../results/2026-12-17-context-downstream.md) contain actual KL, logit errors, task/choice outcomes, paired context intervals, maxima and two measured candidate frontiers. New actual values remain separate from the unchanged prior forecasts.

At Qwen3 rank8, 73,764 bytes, endpoint-context weighting reduces observed endpoint mean KL from 0.0033723380 to 0.0020532317 (39.115%), while continuation mean KL increases from 0.0018541197 to 0.0021392686 (15.379%). Authored task accuracy remains 11/16 and endpoint choice agreement with original remains 16/16. The descriptive paired90% intervals for both mean differences include zero. This is a sample tradeoff, not evidence of uniform improvement or broad generalization.

At Qwen2.5 rank8, 110,628 bytes, continuation-context weighting increases actual continuation mean KL from 0.0017373276 to 0.0019343622 (11.341%). Endpoint KL increases from 0.0007731516 to 0.0011352145 (46.829%). Task accuracy changes from 11/16 to 9/16 and choice agreement with original changes from 16/16 to 14/16. Both paired90% mean-difference intervals are positive in this small sample. The earlier offline forecast instead predicted a 0.782% continuation-KL decrease. Lower geometric reconstruction error and that forecast decrease did not translate into better measured behavior for this candidate.

For full regression, observed continuation mean KL decreases under continuation-context weighting by 9.050% on Qwen3 and 9.793% on Qwen2.5. These comparisons retain the full-size budgets (4,206,596 and 9,455,620 bytes); their paired intervals include zero. Full-regression outcomes must not be presented as compact-budget improvements.

## Pareto and consequence

The current geometric/scalar-context candidate frontiers use actual endpoint mean KL, actual continuation mean KL and FP32 parameter bytes. A separate combined universe retains old spatially weighted methods measured on the exact same contexts. New geometric controls replace duplicate old controls only after exact replay confirmation.

The combined Qwen2.5 frontier remains ordinary PCA rank8 and old spatially weighted PCA rank4; neither new scalar compact predictor is added. Qwen3 has additional tradeoff points from endpoint-context rank4/rank8 and continuation-context full regression alongside existing compact alternatives. Exact observed dominance is not a statistical guarantee; task accuracy or maximum-KL objectives can change the frontier. No KL acceptance tolerance or automatic winner is introduced.

Retain geometric compact references and document the new scalar variants as mixed/negative at compact budgets in this measured scope. This does not refute useful activation compression: it evaluates this particular simple weighting construction at fixed bytes. It does not impose superiority over another sensitivity estimator as a prerequisite for compression.

The immediate downstream activity is complete. Further claims of generalization require a separately locked evaluation of frozen candidates on unused contexts, potentially the reserved base700 cases, and broader layers/models/tasks/longer repeated execution. Do not recollect existing sensitivity profiles merely to repeat this comparison, tune against the now observed outcomes, or activate approximations in production.

## Concrete answer audit

The [answer-level audit](../results/2026-12-17-context-answer-audit.md) separates original-answer preservation from correctness. Qwen3 changes none of the sixteen endpoint choices under any predictor despite its KL differences. Qwen2.5 endpoint-context rank8 fixes one original sorting error but breaks two correct answers (10/16); continuation-context rank8 fixes none and breaks two (9/16), compared with original/geometric rank8 at 11/16. These are recorded forced-choice A/B decisions, not free-form generated completions. A changed distribution is not automatically worse task behavior, and original output itself can be wrong.
