# Twelve-update continual sideband study

The registered longer stream completed at fixed rank-8 predictor budgets with frozen original model weights. All 48 updates and 30 downstream processes completed. This closes the new-numeric-context twelve-update checkpoint; it does not establish a production knowledge lifecycle or standalone knowledge model.

## Design and evidence

See the [protocol](../continual-long-stream-protocol.md). Each model uses old fitting16 as the replay seed, new stream96 in twelve authored-order batches of eight, and new evaluation32 never ingested. Contexts reuse eight existing task families, with numeric ranges starting at 2000 and 5000. No answer/error selection, method tuning, best-checkpoint selection or acceptance threshold is introduced. Base700 remains unused. All checkpoints are archived before downstream measurement; active stores retain four versions and at most sixteen replay records.

The first attempt stopped during disabled capture because five-digit sorting prompts exceeded 64 tokens; no learning or downstream measurement occurred. That registration and logs remain preserved. A new registration uses four-digit contexts. A vocabulary-only helper using the current llama tokenizer verified all 128 prompts for both original model files: maximum 57 tokens. The model binaries and library hashes are unchanged. This input-budget correction did not use answer quality to choose cases.

34,560 candidate/token comparisons cover 288 unique model-context pairs across three waves. All 864 checkpoint and 864 replay controls have zero logit error. Identity/frozen outputs match exactly across waves; old-cohort execution metadata and original/frozen comparisons reproduce cached measurements exactly. Final source, model, input, capture, checkpoint artifact and learner-state hashes pass. Native summed time is 7,102.992797 seconds; complete study wall time 2:57:16; maximum process RSS 4,040,020 KiB (not GPU memory or inference footprint). Sixteen original-reference observer runs precede the thirty downstream processes.

## Final answer outcomes

These are externally scored A/B choices, not free-generated responses. Original and frozen are separate controls.

| Model | Cohort | Original | Frozen | No replay | Replay |
|---|---|---:|---:|---:|---:|
| q3-gpu-L0 | old | 11/16 | 11/16 | 11/16 | 11/16 |
| q3-gpu-L0 | seen | 70/96 | 69/96 | 70/96 | 70/96 |
| q3-gpu-L0 | held_out | 22/32 | 22/32 | 22/32 | 22/32 |
| q25-gpu-L14 | old | 12/16 | 12/16 | 12/16 | 12/16 |
| q25-gpu-L14 | seen | 66/96 | 66/96 | 65/96 | 65/96 |
| q25-gpu-L14 | held_out | 25/32 | 24/32 | 24/32 | 24/32 |

Every old-cohort answer choice remains identical to frozen throughout all twelve updates. At the final stage every held-out choice also matches frozen. On stream case 56 both Qwen3 learners correct `2656+39` from frozen `2696` to expected `2695`. On stream case 94 both Qwen2.5 learners change the correct ascending order `2095,2098,2102` to the incorrect `2102,2098,2095`. These are the only final choice changes against frozen.

Intermediate outcomes matter. At stage 5 each Qwen3 learner drops to 21/32 held-out correct, on different multiplication cases (expected 63 becomes 64 without replay; expected 288 becomes 289 with replay), then returns to 22/32. Qwen2.5 held-out correctness ranges 24–26/32: no replay reaches 26 at stages 5/9; replay reaches 26 at stage 10; both end at 24. A recurring temporary correction is ascending sort case 06 (`5007,5010,5014`), but it disappears by stages 11/12. All checkpoints and corrections/regressions remain reported; no intermediate checkpoint is selected using these now-consumed outcomes.

For immediate next-batch exposure, the no-replay Qwen3 score changes from 5/8 to 6/8 at update 8. No-replay Qwen2.5 decreases by one correct at updates 9 and 11. Replay has no immediate aggregate next-batch answer-count changes, although later seen/future choices can change. Endpoint/continuation changes are retained separately in the temporal report; they are not answer grades.

## Reconstruction and actual functional effects

Final metrics compare the same contexts and same parameter bytes within a model. KL is deviation from original execution after one FFN boundary replacement and three reference-forced continuation tokens, not a normative answer-quality measure.

| Model | Cohort | Method | Residual MSE | Endpoint KL | Continuation KL |
|---|---|---|---:|---:|---:|
| q3-gpu-L0 | old | frozen | 1.40303897e-06 | 0.00171584798 | 0.00238998845 |
| q3-gpu-L0 | old | no_replay | 1.50789854e-06 | 0.00256341197 | 0.00194268011 |
| q3-gpu-L0 | old | replay | 1.55179356e-06 | 0.00271470659 | 0.00176285562 |
| q3-gpu-L0 | seen | frozen | 8.00777713e-06 | 0.00198733592 | 0.00295482759 |
| q3-gpu-L0 | seen | no_replay | 7.79274554e-06 | 0.00204692517 | 0.00258918555 |
| q3-gpu-L0 | seen | replay | 7.81062919e-06 | 0.00177652826 | 0.00271418161 |
| q3-gpu-L0 | held_out | frozen | 8.81662719e-06 | 0.00251615251 | 0.00186990784 |
| q3-gpu-L0 | held_out | no_replay | 8.63936403e-06 | 0.00218904586 | 0.00197221504 |
| q3-gpu-L0 | held_out | replay | 8.69257759e-06 | 0.00249920345 | 0.0021758007 |
| q25-gpu-L14 | old | frozen | 0.00120763834 | 0.000648313074 | 0.00116740578 |
| q25-gpu-L14 | old | no_replay | 0.00136626296 | 0.000763790801 | 0.00129733927 |
| q25-gpu-L14 | old | replay | 0.00125105992 | 0.000566085194 | 0.00128460215 |
| q25-gpu-L14 | seen | frozen | 0.011237377 | 0.00213781741 | 0.00231918858 |
| q25-gpu-L14 | seen | no_replay | 0.0108359342 | 0.00193790572 | 0.00209249368 |
| q25-gpu-L14 | seen | replay | 0.0107507698 | 0.00180473205 | 0.00220852918 |
| q25-gpu-L14 | held_out | frozen | 0.0119558138 | 0.00216809941 | 0.00194887352 |
| q25-gpu-L14 | held_out | no_replay | 0.0115999962 | 0.0021638753 | 0.00193410443 |
| q25-gpu-L14 | held_out | replay | 0.0115346128 | 0.00207911286 | 0.00197396126 |

Both updating methods reduce stream and held-out geometric MSE versus frozen, while old geometric MSE rises. Replay reduces final old MSE versus no replay for Qwen2.5 (0.00125105992 versus 0.00136626296), but increases it for Qwen3 (1.55179356e-6 versus 1.50789854e-6). Thus the shorter study's geometric replay retention result does not transfer uniformly to this longer stream.

At fixed final bytes, replay has lower old-cohort continuation KL than no replay on both models, but higher continuation KL on both stream and held-out cohorts. Endpoint KL has different tradeoffs. All final held-out paired 90% KL-difference intervals include zero. On Qwen2.5 stream contexts the replay-minus-no-replay continuation difference is +0.0001160355, descriptive 90% interval [0.000004864, 0.000254067], despite both methods returning the same 65/96 correct. Paired context bootstraps use 1,000 resamples, seed 113; no multiple-comparison/population guarantee, acceptance gate or forecast evidence is inferred. Actual measured Pareto frontiers are retained per cohort/stage with no policy or automatic winner.

## Costs and scope

| Model | Method | Predictor bytes | Live store bytes | Research archive bytes | Update/lifecycle seconds | Solver seconds |
|---|---|---:|---:|---:|---:|---:|
| q3-gpu-L0 | no_replay | 73764 | 4224221 | 12656662 | 12.3504 | 0.1875 |
| q3-gpu-L0 | replay | 73764 | 4224710 | 12657809 | 13.2059 | 0.5845 |
| q25-gpu-L14 | no_replay | 110628 | 6125717 | 18362736 | 19.1646 | 0.4821 |
| q25-gpu-L14 | replay | 110628 | 6126774 | 18361567 | 17.9158 | 0.6423 |

The final reservoir contains three old and thirteen stream references for each model/method. The no-replay control retains but does not fit memory. Rank, decoder, normalization and predictor bytes never change. Every update checks prepare/publication, store reopen, rollback of parameters/replay/RNG and exact roundtrip restoration; bounded retention and external checkpoint archives remain separate. Update/lifecycle timings include file-backed publication, archive and diagnostic rollback work but exclude initial observation admission and full reference collection. They are not production update latency or net inference speedup.

Python discovery passes 123 test executions (including pre-existing re-imported test classes); both ALC CTest targets pass and type checking passes after the fixture-budget correction. The actual study verifies the same lifecycle on all 48 original-reference updates. No numerical primitive, training objective, original model parameter or production inference integration changes.

The component supports the measured continual-update mechanics at constant representation bytes. Output outcomes are small and non-monotonic; replay does not consistently improve geometric retention or functional behavior in these scopes. Preserve frozen/no-replay controls and all negative/transient results. Larger nonstationary streams, new task families, capacity migration, production observer/request-boundary integration and source-model-independent execution remain separate work.

Local deliverables: `alc-long-stream-report.md`, `alc-long-stream-results.json`, `alc-long-stream-evidence.zip`, `alc-long-stream-sources.zip`, and the three stage plots. The evidence package contains all native probes/results/reports and checkpoint stores; large raw reference captures remain in the bound local study directory with their SHA-256 receipts, rather than duplicated into the package.
