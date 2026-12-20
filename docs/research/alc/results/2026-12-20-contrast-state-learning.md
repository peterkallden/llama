# Fixed-budget cross-context contrast correction pilot

The registered study uses the previous positive-contract capture, frozen v19,
two training pairs and the same eight original-reference replay rows per
condition. Fit all three conditions with penalty 0.02 and gain one; do not select
or tune on evaluation. Rank eight, decoder, normalization and **110,628 FP32
parameter bytes** remain unchanged. No original weights or continual store change.

## Actual native results

| Condition | Training parser + intent fields | Evaluation parser + intent fields |
|---|---:|---:|
| frozen | 2/2 | 1/2 |
| slot_explanation | 2/2 | 1/2 |
| verified_examples | 2/2 | 1/2 |
| combined | 2/2 | 1/2 |

The original/identity replay and cached frozen-v19 token and logit controls are
exact. All 24 generated responses terminate at EOG. No dataset tool is executed;
parser validity plus explicit requested-field checks are not a full end-to-end
aggregation-quality test. All twelve learned-candidate responses are token-identical
to the corresponding previous absolute positive-state candidates.

The failing held-out request still produces:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount as total_amount
group_by: region
```

This has four values for three positional measure slots. The parser rejects it.
The earlier positive-example reference produced `measure: sum amount total_amount`.
Both historical evaluation cases remain excluded from target updates and replay.
They are consumed diagnostic cases, not independent task-family generalization.

## Geometric training objective

The new target is the paired difference `conditioned_after - base_after`, learned
as a change from the parent prediction. It is not token/preference training.

| Condition | Correction MSE before | Correction MSE after |
|---|---:|---:|
| slot_explanation | 0.033410381 | 0.032669776 |
| verified_examples | 0.066918630 | 0.062133018 |
| combined | 0.054958606 | 0.052083763 |

Replay MSE remains about 0.037050; these eight rows are fitting references, not an
independent retention test. Smaller correction MSE did not repair the response.

## Why this objective was barely distinct in this capture

A post-run parameter comparison, using no new model execution, finds maximum
encoder differences of 2.51–2.53e-7 versus the previous absolute-state candidates.
The original parent error has RMS 0.503386, but its projection onto the fixed
decoder rows has RMS only 5.74e-6. The two objectives differ by that parent error;
its component orthogonal to the decoder cannot change the encoder solution.
The numerical observation explains their near-identical updates in this fixture.
It does not prove that no functionally useful point exists in the decoder span,
or identify the cause of the broader failure to preserve the correction.
An analytic synthetic test covers the exact orthogonal-error equivalence.

## FlyDelta reuse boundary and next work

This transfers FlyDelta's paired-difference idea and reuses ALC's numerical and
replay seams. It does not call FlyDelta's direction builder or reproduce its full
verified contrast-repair flow. Both training controls already yield valid calls;
they are not verified negatives. The study is a conditioned-state contrast pilot.

A read-only audit of imported FlyDelta material finds 106 available contrast
trajectories, all unassigned, with two distinct stored group keys. Identity fields
are populated, but they still need a native capture/model-boundary mapping and
explicit group-aware partitions. Availability and producer verification do not
by themselves establish baseline failure, model compatibility or learning admission.
Do not treat 106 rows as 106 independent problems.

Next bind genuine repair/preference material and test a functionally different
objective or learned representation, with independent retention/generalization
families. Do not spend another GPU sweep merely renaming an equivalent geometric
objective, tune on these consumed evaluation cases or increase size by default.

## Verification

108 Python tests pass through the existing CTest target, including five new
contrast tests; type checking passes. The native GPU study completes in 137.68
seconds. No C++ source changed and no native rebuild was needed. Native source
snapshots preserve the executed version; the final analytic test was added after
the run without changing the learner algorithm.
