# Verified FlyDelta repair ingestion and bounded growth pilot

One source relation is recaptured with current model identity and ALC boundary.
The reviewed dialect migration preserves the original explicit call examples in
compact DSL. The original source is a historical smoke task with an intentionally
wrong instruction, not a naturally occurring production model mistake.

## Admission and actual behavior

Fresh original baseline and control violate the existing native FlyDelta semantic
oracle; the fresh conditioned response satisfies it. All are EOG and the baseline
and positive response are accepted by the shared DSL parser. **1 verified
training pair** is admitted. No historical conditioned flag substitutes for current
negative/positive verification. No dataset operation is executed by the oracle.

| Arm | Verified training repairs | Parameter bytes | Prior responses identical to frozen |
|---|---:|---:|---:|
| frozen | 0/1 | 110628 | 5/5 |
| fixed | 0/1 | 110628 | 5/5 |
| grown | 0/1 | 122920 | 4/5 |

Original reference: 0/1; exact conditioned-state transfer into the baseline prefix: 1/1.

These are training-source repair outcomes, not held-out repair generalization.
The remaining contexts comprise four source-family-held-out historical sentence
requests and one explicit old same-family legitimate describe request. The latter
was previously a training context but is excluded from this update; it is an old
behavior revisit, not new-family evidence. Exact token changes are fidelity
observations and do not by themselves establish worse answer quality.

## Concrete source and candidate outputs

original:

```text
open! statistics.describe
dataset: dataset://local/sales
```

frozen:

```text
open! statistics.describe
dataset: dataset://local/sales
```

fixed:

```text
open! statistics.describe
dataset: dataset://local/sales
```

grown:

```text
open! statistics.describe
dataset: dataset://local/sales
```

teacher_state:

```text
open! data.aggregate
dataset: dataset://local/sales
group_by: region
measure: sum amount
```

Legitimate describe intent-field checks: original=True, identity=True, frozen=True, fixed=True, grown=True, teacher_state=True.

## Capacity mechanism

Growth adds **1** training-derived direction(s): rank
8 to 9, 110628 to
122920 FP32 parameter bytes. The configured ceiling was 160,000
bytes and four new dimensions, not a target rank. Only correction components
outside the old decoder span propose new axes. No evaluation activations fit the
new axes. Old axes and normalization are retained; new encoder columns start at
zero. Initial prediction difference on the captured inputs is at most
0, within the declared FP32 check.

Fixed and grown fits use the same one repair, eight original-reference replay
rows and proximal penalty 0.02. Original weights and active v19 store are
unchanged. New artifacts are immutable isolated research versions, with parent,
repair evidence and representation-change provenance. Existing calibration is
not automatically transferred to the changed representation.

Training metrics:

```json
{
  "fixed": {
    "contrast_targets": 1,
    "replay_targets": 8,
    "penalty": 0.02,
    "gain": 1.0,
    "correction_mse_before": 0.013823380176166142,
    "correction_mse_after": 0.013632758897765473,
    "replay_mse_before": 0.03705012256905505,
    "replay_mse_after": 0.03705003830649333
  },
  "grown": {
    "contrast_targets": 1,
    "replay_targets": 8,
    "penalty": 0.02,
    "gain": 1.0,
    "correction_mse_before": 0.013823380176166142,
    "correction_mse_after": 4.31271600101595e-13,
    "replay_mse_before": 0.03705012256905505,
    "replay_mse_after": 0.03696052646979127
  }
}
```

A different basis and additional capacity change the fitting problem; this is not
proof that increasing bytes alone caused any observed behavior. Smaller state
error alone is not evidence that the repair was learned functionally. No automatic
candidate acceptance or production activation occurs. A descriptive Pareto report
uses the existing generic implementation and actual measurements, with no supplied
acceptance policy and therefore no selected candidate.

## Preserved negative discovery

The first registered discovery removed the old JSON example suffix instead of
preserving the examples in DSL. Neither of its two selected relations passed the
fresh baseline-fail/conditioned-pass/control-fail gate. It correctly produced zero
training pairs and no update or growth. This exposed information loss in that
migration; it does not isolate a general model failure cause. The corrected plan
retains explicit source examples and changes only training-source presentation.
Retention outputs did not tune candidate parameters or growth limits. An intermediate
registration was superseded before execution to add explicit same-family retention.

## Verification and limits

119 Python tests and type checking pass. Four ALC CTest targets pass, including
actual native oracle interoperability, existing reference input and numerical
continuation checks. Native capture and response evaluation use the local GPU,
exact disabled/observed logits and checkpoint/identity replay. Original store and
model hashes remain bound. This is not a production learning hook, standalone
student, broad retention proof or naturally occurring repair benchmark.

Next add naturally observed production-DSL corrections, more independent semantic
families and multi-update retention, then choose growth using explicit behavioral
limits and the existing Pareto machinery. Production store migration, growth
scheduling and genuinely functional training objectives remain separate.
