# Natural repair study, continual retention and size selection

## Current evidence boundary

The source audit covers the two selected local agent roots, all 295 Cozo databases,
their learning/lifecycle tables and offline corpus manifests. It finds zero
learning transactions, zero candidate lifecycle records and no offline corpus
bundles. The 412 lifecycle events are FlyDelta experiment/result records, not 412
repair examples. Refreshing the two resource catalogues yields the same 276
material records and unchanged context/verifier payloads as before. Existing
controlled repairs are not reclassified as natural observations.

This scope does not prove that no other data root exists. Natural training,
calibration and final-evaluation repair data are missing in the inspected roots.
No new model study or empirically accepted size choice is reported.

## Source inventory and safe snapshots

`audit_learning_sources.py` reuses the existing Cozo snapshot/import machinery.
It records bounded relation counts, truncation, errors and snapshot hashes. Counts,
namespace names and filenames never establish training admission or natural
origin. Candidate approval is inventory metadata; this audit adds no FlyDelta
promotion prerequisite to ALC's separate fresh pair verifier.

Two historical databases had hot SQLite rollback journals. Read-only SQLite backup
could not recover them without writing. The staging adapter now performs recovery
only in a stable owned copy, verifies original main/journal hashes before and after,
and backs up that recovered copy. It refuses that fallback with a source WAL.
Original stores remain unopened for writes. Tests create a real interrupted
transaction and verify both recovered committed data and unchanged source bytes.

## Explicit study data

`runtime/repair_study.py` checks curator-supplied task identities, semantic families,
source references and source classes. Source classes are annotations with lineage,
not proof inferred from model output. Fresh native repair verification remains
mandatory before fitting. Train/calibration/final cohorts in a natural-data study
cannot contain controlled or unknown-origin subjects. Existing controlled tasks
may be explicitly retained for discovery and old-behavior retention.

Partition by underlying task, never individual paraphrase. Optional family-disjoint
mode adds a stronger family boundary. Coverage minima count distinct qualifying
tasks. The schedule must include distinct training subjects exactly once over the
configured number of updates. Calibration/final subjects cannot enter update batches
or repair replay. A missing-data assessment returns no selected representation and
starts no model evaluation.

The example research protocol requests three updates, three natural training tasks
across at least two training families, two natural calibration tasks, two natural
final tasks and two old retention tasks. These configurable small-checkpoint counts
are not claims of statistical sufficiency or production readiness.

## Sequential fixed and adaptive branches

`learning/repair_stream.py` reuses verified positive-state fitting, original-reference
replay, the existing repair reservoir sampler and append-only growth. Both branches
receive the same fresh pairs and sampled repair history. Original replay stays a
separate typed input. Evaluated growth dimensions and maximum bytes are explicit.
Identical parameter candidates share a measurement; all compared budgets use the
same calibration/retention inputs.

Each step proposes fixed-size and bounded-grown candidates from its pinned parent.
Only observed calibration behavior selects a candidate. If none meets the policy,
the previous parent remains; admitted repair data still enter bounded replay.
Checkpoint and evaluator callbacks must not mutate parameter arrays. Existing
immutable JSON/NPZ export is used; there is no new runtime, production store,
namespace-specific learner or daemon activation.

Training diagnostics separately measure previously seen repair cases after each
update, count known failures among cases verified earlier and keep unknown results
separate. These are acquired-repair retention checks, not independent generalization.
They are reported after selection and are not silently mixed into held-out
calibration metrics.
All choices/checkpoints are locked before final subjects are passed to evaluation.
The final evaluator receives the frozen baseline plus every retained study checkpoint,
allowing the full trajectory to be checked without final-set selection feedback.

## Native evaluation and functional limits

`runtime/stream_evaluation.py` connects the orchestration to the existing native
continuation engine, reference/identity controls, predictor export and FlyDelta
C++ dataset oracle adapter. Other semantic verifiers may be supplied through the
same host callback. Native candidate/trajectory batches respect the existing
twelve-arm budget, including identity and retention-reference controls.
Unsupported verification remains unknown. It never substitutes
exact text equality or state MSE for semantic success.

Retention reference predictions come from the sideband frozen before the study,
not merely the original model: previously learned knowledge may exceed the original
model's answers. Original execution remains a separate native control. New repair
responses must satisfy their verifier and the registered completion condition.

`evaluation/growth_selection.py` computes:

- Repair failure rate: failed verified repairs / calibration repair cases.
- Retention regression rate: previously passing cases now failing / retention cases.
- Retention failure rate: currently failing / retention cases, separately.
- Format failure rate: format failures / applicable format cases. Non-tool tasks
  are not assigned an artificial DSL failure. No applicable format means no format
  violation; a missing required format receipt means missing evidence.

Unknown verification leaves quality metrics unavailable. Comparisons require equal
explicit case coverage. Forecasts and final-evaluation rows are rejected by the
selection interface. Existing generic Pareto analysis selects the smallest feasible
parameter byte size using only explicit limits. Without a policy there is no choice.

The example research policy requires zero verified calibration repair failures,
zero additional retention failures, zero applicable format failures and at most
160,000 FP32 parameter bytes. These are reviewable configuration values for the
small study, not empirically calibrated universal thresholds. No policy can make
missing data or unsupported verification feasible.

## Verification and outstanding work

Model-free tests cover warm multi-update flow, replay, independent partitioning,
final-only-after-lock ordering, mutation rejection, acquired-repair forgetting,
unknown evidence, token-independent quality metrics, byte-constrained selection,
source-bound readiness and SQLite recovery. Native wiring uses explicit mocks in
those tests; this is not a new natural-data model result. Existing native CTests
continue to pass.

A qualified natural corpus and its bound verification contracts are required to
execute the actual independent study. Production scheduling and automatic active
version publication remain outside this slice.
