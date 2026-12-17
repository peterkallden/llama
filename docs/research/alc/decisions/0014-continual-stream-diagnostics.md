# ADR 0014: Fixed-budget continual stream and replay diagnostics

Status: measured diagnostic study complete; no automatic winner or production activation.

## Fixed design

The [registered protocol](../continual-stream-protocol.md) compares frozen rank 8 sidebands, warm proximal updates without explicit replay, and updates with replay. Three batches of eight previous calibration references follow the original fitting 16 seed. A separate reused evaluation 16 cohort is never ingested. Source split labels remain intact and host learning-role mapping is explicit. These are engineering contexts, not an independent generalization holdout. Base700 remains unused.

Both models keep decoder/normalization and predictor budgets fixed at 73,764 bytes (Qwen3 L0) and 110,628 bytes (Qwen2.5 L14). Both learners retain up to 16 replay records. Explicit replay_sample=0 is now supported for a general no-replay control; defaults are unchanged. Sum-loss penalties 0.01 and 0.02 match mean-loss prior strength 0.00125 for 8 versus 16 training rows. No labels or measured outcomes determine training, stream order or checkpoint selection.

The native codec accepts explicit scoring partitions while preserving its prior evaluation default. This permits replay of original train/calibration/evaluation records without relabeling cases. All twelve updated checkpoint artifacts are locked before any downstream measurement.

## Evidence and outcomes

The [full results](../results/2026-12-17-continual-stream.md) contain all stages/cohorts, paired intervals, pre/post batch exposure, future-stream prefixes, actual KL/logit metrics, geometric errors, answer transitions, costs and measured Pareto frontiers.

Six serial native GPU processes produce 3,584 candidate/token comparisons over 112 model-context pairs. All 112 checkpoint and 112 replay controls pass, and frozen/identity outputs exactly reproduce cached native rows in every cohort/step. No new reference capture or sensitivity profiles are collected. Original model files, source/input bindings, checkpoint artifacts and final learner states remain unchanged. Full wall time is 17:21.23; peak process RSS 1,204,128 KiB. Both ALC CTests pass (73 Python cases), as does type checking.

After stage 3, replay has lower old-cohort geometric MSE than no replay: Qwen3 1.4977988e-6 versus 1.6021436e-6; Qwen2.5 0.0012472111 versus 0.0012918843. Both remain above their frozen old-cohort reconstruction errors. Stream reconstruction is also lower with replay than without. This is measured reconstruction retention, not proof of superior output behavior.

For Qwen3 old cases, actual endpoint mean KL with replay is 0.002428193 versus 0.002652688 without replay, but continuation mean KL is 0.002311748 versus 0.002190633. For Qwen2.5 old cases, both actual means are lower with replay (endpoint 0.000491452 versus 0.000734872; continuation 0.001218717 versus 0.001285053). Those old-cohort paired 90% differences include zero. Actual continuation KL on stream cases is higher with replay on both models; the Qwen2.5 paired 90% difference is positive in this small reused sample.

All old and stream answer choices remain unchanged across every stage/method: Qwen3 11/16 old and 17/24 stream; Qwen2.5 12/16 old and 15/24 stream. Thus no scored old-answer forgetting or new-answer improvement is observed there despite reconstruction and distribution changes.

On the separate Qwen2.5 diagnostic cohort, final frozen/no-replay/replay scores are 11/16, 11/16, 10/16. No replay corrects the original ascending-sort case 06 but breaks case 14; replay breaks case 14 without that correction. Temporary set-removal regressions without replay at stages 1/2 disappear at stage 3. All concrete changed A/B answers are retained. The final Qwen3 diagnostic score stays 11/16 for all methods. Lower KL must not be relabeled as higher answer quality.

## Cost and interpretation

The three published updates take approximately 0.88/1.24 seconds for Qwen3 without/with replay and 1.67/1.61 seconds for Qwen2.5 in this local file-backed run. Solver/training diagnostics, collection time, replay bytes and full-history storage are recorded separately. These small timing differences are not a production latency or net inference-speedup result. Predictor bytes remain constant; four-version stores total about 4.21 MB and 6.11 MB per respective model/method, including JSON replay and history.

Replay dampens geometric drift in this test, but no consistent answer-quality advantage is established. Retain the frozen reference and no-replay control. Do not select a checkpoint from these consumed outcomes, infer universal forgetting protection, or activate approximations in production. Broader/longer independent stream evaluation, functional objectives or explicit capacity migration, and a production observer/request-boundary connection remain separate work. The original model is still required for internal activation inputs and reference observations.
