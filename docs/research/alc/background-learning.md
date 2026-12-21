# Registered studies and background sideband publication

This completes the executable connections for the multi-update study, size choice
and research-sideband publication. It deliberately accepts explicitly registered,
partitioned study jobs. The later [producer/input adapter](study-inputs.md) can create source-bound jobs
from qualified evidence; pending sources cannot bypass its admission checks.

## Existing components and ownership

- `runtime/repair_session.py` checks study readiness, rechecks cached frozen native
  proofs, derives training targets, invokes the existing stream/evaluator, stores
  immutable checkpoints, and validates one locked result.
- `learning/repair_stream.py` compares fixed-size and bounded append-only growth
  with common original-reference and repair replay. Calibration uses the existing
  generic Pareto selector; all choices lock before final trajectory measurement.
- `runtime/learning_cycle.py` is one bounded tick called by the existing offline
  adaptation worker through `collect_learning_data.py --learning-config PATH`.
  It invokes the session CLI in an owned process group with an outer deadline.
- `ContinualSideband.prepare_validated` stages the resulting FP32 parameters in
  the existing VersionStore. `publish`, `open_request` and `rollback` retain their
  existing responsibilities. There is no additional production database, daemon
  or inference engine.

## Input contract

`repair-session.example.json` embeds the existing configurable study policy and
starts with empty subjects. It reports blocked readiness; it is not example data.
An operator supplies subjects with the following fields:

```json
{
  "id": "opaque-subject-id",
  "task_key": "underlying-task-id",
  "family": "semantic-family-id",
  "split": "train",
  "source_class": "natural_observation",
  "source_refs": ["exact-producer-resource-reference"],
  "qualification_run": "/absolute/path/to/completed/qualification/run"
}
```

Bind each run's `request.json` and `verification.json` by absolute path and SHA-256
in the job's `input_bindings`. Job paths are absolute; cycle-config paths may be
relative to that config. Use the existing source qualification stage to obtain
native proofs. The session recomputes native oracle receipts and checks model,
executables/libraries, actual inputs, capture/probe bindings and original identity
execution through the existing proof reader. It does not accept supplied `pair`
or `case` arrays as training truth. Only train subjects generate state targets and
original-reference replay; calibration, final and retention views remain outside
training. Non-retention repair subjects require verified baseline-fail,
conditioned-pass, control-fail evidence. The positive-only adapter instead requires
a known successful original conditioned response without fabricated contrasts. Retention may explicitly choose another
recorded `role` supported by its verifier.

Producer partitions and recorded source origin/task/family are preserved. Missing
producer partition lineage cannot be guessed from a discovery execution tag.
An explicit discovery/unassigned source can be assigned a study partition;
an evaluation source cannot become train. Identical recorded role inputs cannot
cross task/partition assignments. Existing repair replay preserves task/family
lineage and is checked against the new held-out cohorts. Known original-reference
replay lineage is checked too. Curators remain responsible for semantic independence
and for recording whether an old benchmark is reused; rerunning old final cases
never creates a new independent result. The currently inspected natural sources
are insufficient, so no natural-data study is claimed.

At most 128 subjects, 16 updates and four growth choices are accepted by the
session. Replay capacities, growth sizes, quality limits and parameter byte limits
are explicit study configuration. Example zero-failure limits are illustrative
contracts, not universal model thresholds.

## Selection versus publication validation

Only observed calibration repairs and retention behavior select the minimum-size
feasible candidate. The fixed and adaptive branches receive identical evidence.
The publication candidate is the last adaptive checkpoint, selected before final
measurement; final results never choose between branches or earlier checkpoints.
Final repair behavior must satisfy the registered policy, together with the locked
calibration retention receipts. Missing required quality evidence cannot pass its
limits. A failed validation vetoes publication without trying another candidate.
This is final repair validation plus calibration retention, not an independent new
final retention cohort.

A successful result records all actual parameter bytes, raw native measurements,
checkpoints, input/output hashes, source snapshots and replay state. Forecasts,
state reconstruction error and token equality do not replace semantic quality.

## Background operation and request boundaries

```sh
python3 pocs/agent/alc/run_learning_cycle.py --config /operator/learning-cycle.json
# Or append to the existing collection worker command:
--collection-argument --learning-config \
--collection-argument /operator/learning-cycle.json
```

A `--watch` worker repeats this existing collection command. Its collection timeout
must cover the configured serial study deadline plus collection/qualification time.
Jobs are explicit immutable inputs and are not inferred from namespaces. The cycle
records bounded history under the existing sideband store's `learning/` directory.
The OS-owned collector lock serializes ticks while ordinary request snapshots can
still open the old version. New training is limited by `max_jobs_per_tick`.
Timeout stops the owned Python/native process group. Completed studies are reused;
incomplete interrupted studies retain diagnostics and fail without automatic
retraining against consumed final data. Changing a job deliberately creates a new
job identity; this does not establish fresh independent evaluation.

With `automatic_publication=false` a validated version remains prepared. Enabling
publication later reuses the same result. Publication rejects a changed active
parent. Interrupted publication can recover an already prepared version from its
bound receipt, and an already published version is idempotent. Explicit rollback
is not undone by the next tick. Model binding and stale-version checks remain in
the existing store.

Normalization and old decoder axes remain frozen. Explicit per-study byte ceilings
allow appended axes; ordinary reference updates after growth retain that rank.
Original-reference replay, repair replay, RNG and provenance are versioned together,
so restart and rollback restore learning state. New reference observations queued
while training remain pending. The imported config's rank/byte fields describe
initial capacity; active `status.parameter_bytes` is the current actual size.

A request calls `open_request()` once and keeps its read-only snapshot for its
entire lifetime. Publishing changes the pointer read by subsequent requests;
existing snapshots keep their old arrays even after file retention. This slice
publishes the research sideband, **not** an active approximation in llama-agent's
production C++ inference path. The daemon observer/consumer connection remains a
separate integration checkpoint; original-model weights remain frozen throughout.

## Verification boundary

End-to-end numerical simulations cover sequential fitting, fixed/grown comparison,
Pareto choice, final veto, version publication, pinned requests, restart, rollback,
continued repair replay and interruption recovery. Native adapter tests explicitly
mock model execution. An actual adaptation-worker subprocess also drives the
learning hook and records missing-data blockage without training. These establish
engineering behavior, not new model quality or natural repair generalization.
