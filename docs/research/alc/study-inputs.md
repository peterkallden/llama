# Producer evidence and qualified study inputs

The ingestion path remains one model-compatible shared ALC pool. Namespaces,
projects and sessions are source provenance, not learner or partition identities.
This slice supplies an explicit host recording API and connects qualified evidence
to the existing registered study/background learning path.

## Host recording through existing FlyDelta resources

`tools/agent/adaptation/flydelta/learning-source.h/.cpp` exposes
`daemon_flydelta_persist_learning_source` next to the existing teaching publisher.
A host supplies an approved teaching relation, the **actual post-presentation
pre-generation requests**, verification tool schemas, a concrete verifier document,
explicit family, producer partition and source-class attestation. The API stores
linked context/verifier resources and publishes the relation last through the
existing resource store. Original relation/context references remain provenance.
It does not render new instructions, infer intent, generate controls, modify model
weights or turn user assertions into semantic verification.

The initial context contract supports explicitly declared prepared compact DSL.
Native tool envelopes, JSON response-schema modes, interventions and incomplete
presentation are refused. Recorded prepared DSL grammar is preserved.
Model-facing messages and verification schemas are serialized using the existing
chat serializers. `flydelta-learning-context.v1` wraps the preserved `chat`,
`capture_mode: model_generation`, trace identity and parent reference. The daemon
context reader and ALC importer both understand it. `learning_source` on the
relation records `flydelta-learning-source.v1`, source class, producer split,
semantic family, task key and parent relation reference. Legacy publications remain
valid without this metadata and keep their original unknown/unassigned status.

This is an opt-in host publication boundary. Existing producers that only have
opaque references, incomplete old prompts or forced answer contexts are **not**
automatically upgraded. A live repair producer must call it while the exact
requests/contracts are available and only after its existing host approval.
The later [live producer integration](live-learning-producers.md) connects supported
tool generations and execution outcomes under existing collection permissions.
Ordinary success requires existing bound workflow checks or a registered host verifier to become a positive
demonstration; the direct publication API does not record every chat request.

The SemiOracle path inspected in this work constructs `host.forced_context.v1`
with an already inserted assistant action. It is not an ordinary prompt awaiting
a new model answer. The importer keeps it pending with an explicit typed-context
adapter requirement. Similarly, raw layer-input vectors do not become FFN residual
pairs. A missing resource/verifier is not replaced with a made-up contract.

## Qualification and source identity

The importer preserves producer partition/family/source class and retains both
unwrapped chat and its original envelope. Qualification uses the producer's explicit
class unless an operator supplies a separate attestation. Original-reference,
positive-only and repair routes remain distinct.

A native proof may be shared for identical actual inputs across source references.
The study subject consequently binds its own qualification decision and the native
proof separately. Source class, family, task and partition come from that source's
approved decision, not from the source that originally populated the execution
cache. The session verifies the decision batch hash, exact decision identity,
functional verification key, model boundary and native manifest binding before
rechecking the actual proof and deriving any numerical target.

Positive-only subjects need a completed, parser-valid, known successful original
response. No failed baseline/control is manufactured. Their typed
`verified_positive_state` target reproduces the original state in its own recorded
context. This is not a claim that the behavior transfers into an ordinary context
without the demonstration. Repair targets retain the existing full contrast gate.
Both reuse the same generic positive-state numerical update and bounded growth;
semantic evidence stays outside the numerical implementation. Mixed studies expose
`task_failure_rate`; `repair_failure_rate` is retained as its legacy cohort alias.

## Automatic study input construction

`build_study_inputs.py QUALIFICATION_BATCH --config CONFIG` consumes immutable
qualification decisions. The existing worker collector accepts
`--study-inputs-config CONFIG` after `--qualification-config`. The builder:

1. Selects approved supported subjects with explicit task/family and bound native
   proof. Positive-only and repair routes are preserved. Other types are reported.
2. Honors recorded producer partitions. Only unassigned subjects are distributed
   by a stable hash of the explicit task/family identity, seed and configured
   weights. Arrival order, namespace, expected answers and measured quality never
   determine the split. Discovery remains discovery.
3. Deduplicates underlying tasks, rejects conflicting task/family partitions and
   isolates model boundaries. It never silently rebalances consumed cases to make
   a study appear ready.
4. Checks the existing configurable natural-origin, distinct-task/family and
   multi-update schedule requirements. A missing-data report starts no model work.
5. Publishes an immutable `alc-repair-session.v1` job only when metadata readiness
   passes. The session still rechecks native semantic admission before fitting.

The example has positive split weights for train/calibration/evaluation/retention,
a batch size, seed and explicit storage/count bounds. Changing partition policy
requires a new root. Hash weights are assignment policy, not quality thresholds or
a guarantee of enough independent cases. Curators remain responsible for truthful
underlying task/family identities and origin attestations.

Emitted train/calibration/evaluation/discovery tasks and partition units are reserved
for that immutable study. Subsequent ticks do not emit them as a new independent
study. Retention subjects can be reused as an explicitly old-behavior cohort.
Reservations mean assigned to a job, not proof that training occurred. A failed
job does not silently consume the same final subjects again. Approved original
reference inputs are listed separately in the report; they are not relabeled as
semantically verified repair tasks. Train-role reference observations are derived
by the study adapter and enter versioned replay through the existing lifecycle.

## Existing worker integration

```sh
# Append to the existing collector argv:
--qualification-config /operator/qualification.json \
--study-inputs-config /operator/study-inputs.json \
--learning-config /operator/learning-cycle.json
```

The worker receives each as `--collection-argument` plus its literal value.
Set the optional learning-cycle `jobs_root` to the study-input output root. That
reader verifies generated job hashes, merges the bounded explicit jobs and uses
the existing cycle. Omit these options to retain prior collection behavior. No
new worker, database, learner per namespace or production inference activation is
introduced.

## Verification boundary

The native producer contract is exercised with a real C++ resource store, exported
as controlled fixture evidence, then read by the actual Python importer and
qualifier. It preserves exact messages, DSL schemas, controlled origin and an
evaluation partition; without a new native verification it remains pending.
Worker subprocess tests exercise collect -> qualify -> study readiness -> idle
learning with insufficient data. Numerical tests exercise positive-only admission,
shared-cache source binding, deterministic partitioning, reservations, corruption,
family leakage and normal study execution. These are engineering checks, not new
natural repair observations or improved model behavior.
