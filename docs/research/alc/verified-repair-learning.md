# FlyDelta repair ingestion and bounded representation growth

## Data flow

`repair_state_learning.py` connects staged FlyDelta teaching relations to a
fresh frozen-model capture, the production compact-DSL parser, the existing
FlyDelta semantic oracle, typed repair targets, original-reference replay and
native downstream comparison. It does not treat the historical
`conditioned_host_verified` flag as proof that the baseline failed.

The explicit experiment plan binds each relation ID and original context hash,
reviewed model-facing views and semantic-family partitions. Namespaces remain
provenance for one shared ALC. Producer partitions cannot be overridden. Exact
model inputs cannot cross train/evaluation boundaries. All three source roles
remain linked to the source verifier and current capture.

The first source pool contains historical smoke tasks. Some baseline prompts
explicitly request the wrong operation and JSON output. Their reviewed experiment
views retain those action instructions and replace the old format/example suffix
with the shared compact-DSL catalog presentation. This is a declared experiment
migration, not an automatic rewrite of the source records, a natural production
failure corpus or an independent generalization dataset.

## Verification and admission

Recapture all views with exact model hash, execution conditions and ALC boundary.
Require disabled/observed agreement and reference/identity replay. Generate the
actual responses and parse DSL using the existing native codec. The small
`llama-alc-repair-verify` adapter sends canonical parsed calls and source verifier
metadata to `common_flydelta_dataset_operation_oracle`; it does not reimplement
that oracle in Python. Unknown or unsupported verification cannot certify a pair.
No dataset tool is executed by this deterministic semantic oracle.

A training pair requires EOG on all three views, a parser-valid baseline with a
known violated verdict, a parser-valid conditioned response with a known satisfied
verdict and a known violated control. Evaluation groups never become targets.
Pairs retain verifier, capture and receipt hashes and are typed
`verified_repair_state`, never same-execution original FFN observations. The
conditioned state came from a different prompt; exact-state transfer is measured
separately, rather than assumed to preserve correctness in the baseline prefix.

The trainer supports two explicit existing objectives: paired correction relative
to the frozen parent, and regression toward the actual verified positive
after-state. Neither changes original model weights. Original-reference replay
keeps its existing admission contract. No eligible repair means no fitting or
growth. Repeated identical pairs are deduplicated; conflicting targets for one
baseline are rejected.

## Growing the encoder and decoder

`numerics/growth.py` is task-independent. It accepts a correction matrix from
training only, a maximum number of new dimensions and an explicit byte ceiling.

For paired correction, use `positive_after - baseline_after`. For absolute
positive-state learning, use `positive_after - parent_predicted_after`. These
are different growth signals: the latter includes the parent approximation error.

1. Find the row space of the current decoder, allowing non-unit axes.
2. Remove that component from the training corrections.
3. Use SVD to identify residual directions. A relative numerical tolerance removes
   roundoff directions; it is not an acceptance threshold for behavior.
4. Append only independent directions permitted by the dimension and byte limits.
5. Retain all old decoder rows and encoder columns. Initialize the new encoder
   columns to zero; normalization and means stay unchanged.
6. Warm-fit the candidate with the same repair/replay data and proximal penalty.

Each new dimension costs `4 * (2 * width + 1)` FP32 bytes: 12,292 bytes at width
1,536. With this parameter layout rank eight is 110,628 bytes and rank twelve
159,796 bytes. A four-direction limit permits fewer directions when the correction
rank or byte budget is smaller. No independent new direction means no forced
capacity increase.

Before fitting, compare the grown and parent predictions on all captured inputs
with explicit FP32 tolerances. The old representation is preserved structurally;
changes in matrix-kernel accumulation order need not be bit-identical. Subsequent
training can update old encoder weights and is not guaranteed to preserve old
behavior; replay and independent retention measurements are still necessary.

Both fixed and grown candidates have immutable artifacts with parent/target
provenance. Growth changes the representation identity: old calibration evidence
must not be inherited automatically. These are isolated research versions. The
fixed-capacity continual store is not silently widened, requests are not switched
mid-flight, and production does not activate a candidate.

## Scope and next integration

An anchor diagnostic found that the grown paired learner reproduced the change
with MSE 4.31e-13 but retained positive-state MSE about 0.269. The anchor preserves
parent approximation error by construction. A separately registered absolute
positive-target follow-up reuses the already bound captures and oracle receipts,
fits axes from positive target error, and runs only native candidate evaluation.
It does not recollect activations or convert consumed retention into fresh
independent confirmation. Frozen/reference/identity/exact-state control answers
must reproduce the preceding recorded run.

The pilots compare all registered candidates and exact-state controls,
without tuning size or selecting on evaluation. Group-held sentence contexts
measure response retention, not broad knowledge or new task-quality improvement.
A smaller training correction error, a new axis, or a satisfied training repair
alone does not establish useful knowledge growth.

Next collect naturally occurring verified repair/preference pairs in compact DSL,
add independent multi-family retention and calibration, and use actual behavioral
measurements and configurable Pareto policies to accept the smallest useful
representation. Production scheduling and representation-aware store migration
remain separate work. The original model and its reference path stay frozen.


## Cached-capture follow-up

Use `repair_state_learning.py register-reuse STUDY OUTPUT --objective positive_state
--max-new-dimensions 4 --max-parameter-bytes 160000`, then `run OUTPUT`. Source
snapshots, input hashes, replay, captures, verification receipts and previous native
outputs are bound before fitting. The alternate `contrast_delta` objective remains
available for explicit comparison. Historical protocols without an objective keep
their original contrast behavior.

Retention distinguishes a source-family-held-out cohort from an explicit revisit
of old same-family behavior. Prior partitions remain in `prior_split`; a revisit
is evaluation-only for the new update and is not described as an independent
held-out family. This permits testing legitimate `statistics.describe` requests
without mislabeling them as negative aggregation examples.
