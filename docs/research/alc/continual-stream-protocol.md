# Registered diagnostic stream comparison

Compare frozen rank 8 sidebands with continual updates without explicit replay and with replay. Use the existing geometric artifacts for Qwen3 L0 (73,764 FP32 parameter bytes) and Qwen2.5 L14 (110,628 bytes). All alternatives within each model have identical predictor bytes, frozen decoder/normalization and the same original-model teacher. No original weight or production activation change.

## Data and temporal roles

Reuse the balanced measurement study's cached references and native controls:

- Old cohort: fitting 16, already seen by the original predictor; seed both learners' replay reservoirs with these observations.
- Learning stream: explicitly repurpose previous calibration 24 references as three successive groups of eight in case-file order. These were not used to fit the original geometric predictor. They were used in earlier measurement calibration and are not globally untouched research data.
- Diagnostic cohort: previous base800 evaluation 16, never ingested by either continual learner. These cases have been consumed in earlier engineering diagnostics, so they are not a new independent generalization holdout.

Keep all original split labels in captured/native records; the study's host adapter explicitly maps calibration records to the learning stream. No task answers, predicted losses, case-family grouping or measured outcomes influence stream order, replay sampling, regularization or checkpoint selection. Base700 remains unused. All checkpoint artifacts are frozen before any native evaluation.

## Matched objectives and controls

Initialize both learners from exact existing FP32 parameters. Use proximal updates around their own previous version. The no-replay control sets replay_sample=0; replay uses eight older samples. Both retain a reservoir of 16, max_pending 8 and four versions, seed 113. Retained memory in the no-replay control is not used for fitting; proximal regularization still preserves a prior on its existing parameters.

The implemented loss is a weighted error sum plus a proximal matrix penalty. Fresh batches contain eight examples. Therefore use sum-loss penalty 0.01 without replay (8 fitting rows), and 0.02 with replay (8 fresh+8 replay rows). Both correspond to mean-loss prior strength 0.00125. This removes a regularization-strength confound from simply doubling training count. No behavior acceptance threshold or predictor-forecast superiority requirement is introduced.

Record three published checkpoints per learner and the common frozen baseline. The rank 8 geometry, decoder and normalization never grow or refit. Verify source, input, checkpoint artifact and final learner-state bindings through the native run. Record observation collection, update/solver cost, predictor bytes, replay bytes and full store bytes separately.

## Native evaluation

Use one native process per model/cohort. Eight arms (identity, frozen, no-replay stages 1–3 and replay stages 1–3) fit the existing maximum of 12. Cohort sizes 16/24/16 remain below the 32-scenario bound. Six serial GPU processes return 3,584 candidate/token comparison rows, plus replay/checkpoint/reference work. No new reference activation capture or sensitivity profiles are collected.

Compare endpoint output distributions and three separately normalized original-reference-forced continuation steps after one boundary replacement. Require every frozen and identity comparison to reproduce the cached native measurements exactly. This is not free-running generation, repeated approximation at each token or a speedup benchmark.

## Analysis

Report all stages and methods. Measure actual KL/logit errors, external answer correctness, original/frozen answer changes and activation reconstruction error. For stream cases, distinguish already-ingested prefixes, not-yet-ingested suffixes and the next batch before/after exposure. Old-cohort drift relative to stage 0 measures distributional retention; answer corrections and regressions are separate.

Use descriptive paired-context bootstrap 90% intervals for mean KL differences, 1,000 resamples, seed 113, retaining all token/error values of a context together. Report absolute errors alongside any relative changes. No multiple-comparison/population guarantee or data-driven winner/threshold selection is claimed.

Compute actual measured Pareto frontiers per model/cohort/stage using parameter bytes, endpoint mean KL and continuation mean KL. Keep answer quality and maximum errors separately available; a changed distribution is not automatically a worse answer. Do not mix forecasts into these frontiers. Retain all negative or mixed results and concrete changed answers.
