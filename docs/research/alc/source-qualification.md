# Automatic source qualification

The existing collection command accepts `--qualification-config PATH`. After each
collection tick, including unchanged imports, it processes the current immutable
material through `runtime/qualification_session.py`. The existing offline worker
watch loop drives both stages. Without this option, collection behavior is unchanged.
There is no new database, inference runtime, training job or activation path.

## Decisions and targets

Each source receives an immutable decision with a stable candidate key, original
reference/catalogue/scope, task/family metadata, producer split, execution binding,
source-class attestation, status and reason codes. Status is `approved`, `rejected`
or `pending`. Approval qualifies evidence; it never sets `training_ready=true`.
Study partitions and typed numerical target construction remain subsequent steps.

- Repair relations require host approval, resolved complete contexts, compatible
  recorded identity and a source verifier. The existing repair admission predicate
  is shared with `verified_pairs`: completed original reference, known oracle,
  parser-valid baseline with semantic failure, parser-valid successful conditioned
  response and unsuccessful control. The three recorded inputs must be distinct.
- Positive relations use only their conditioned view and a known successful semantic
  verification with valid production parsing. No failed baseline/control is required.
- Original-reference captures, including those from successful fresh/cached verification, use the existing capture reader, provenance/model/
  boundary checks and `normalize_observation`. Their producer partitions remain
  recorded; no task oracle is needed to reproduce an unmodified FFN reference.
- Raw layer-input vectors and SFT/DPO text remain typed source material. Without
  their required source/target adapters, they stay pending. A host-authorized vector
  is not relabeled as an original FFN residual or assumed to prove task correctness.

Missing references, unknown verifiers, incomplete generations, unrecorded DSL input
contracts and unavailable typed adapters produce explicit pending reasons. Rejected
source approval, incompatible recorded identity, invalid material and measured failed
repair/positive conditions are distinct from missing evidence. Fresh verification
failures retain bounded diagnostics in the immutable decision batch.

## Existing reference and oracle execution

`runtime/qualification_reference.py` uses the existing capture-only experiment
runner, shared production DSL input path, identity-state continuation probes,
complete downstream summarizer and native FlyDelta oracle bridge. Model, binaries,
execution libraries, input contexts and verifier contracts are bound to their actual
bytes. Observed/disabled logits, checkpoint replay, identity logits and identity
response tokens must match. KV precision and requested GPU execution are checked;
an unavailable requested GPU cannot silently produce an admitted CPU reference.
The current native adapter supports the Qwen2/Qwen3 capture backend and the existing
dataset-operation oracle. Other verifier kinds remain pending without model calls.

Cached runs are reused only when inputs, verifier, numerical binding and executable
identity match. The cache key excludes resource URIs and namespaces, which do not
enter model inputs. A reused response does not transfer a different source's origin
classification. Cached verdicts are independently recomputed by the native oracle
from stored actual original responses; editing an inline positive flag is insufficient.
No model executes for valid cache reuse. Modified/corrupt caches are retained for
inspection and cannot silently approve a candidate.

Fresh model verification is opt-in with `max_fresh_per_tick`, default zero. Attempts
are bounded and scheduled round-robin across pending candidates so one failure does
not monopolize the worker. Reference subprocesses have deadlines and use the frozen
model only. No prompts, expected answers or controls are manufactured to make a source
qualify. Only recorded producer-declared production DSL/catalog inputs are replayed.

## Persistence and configuration

Copy `qualification-config.example.json` and supply the actual model identity and
reference binding. For metadata-only decisions, omit `execution`. Configured execution
is needed for native cache validation and fresh execution. Add the option to the
existing collector invocation:

```sh
# Append to the existing adaptation-worker command, using an outer timeout
# large enough for the configured serial reference calls (for example 1800s).
--collection-argument --qualification-config \
--collection-argument /operator/selected/qualification.json
```

A single tick is also available as:

```sh
python3 pocs/agent/alc/qualify_learning_data.py /selected/immutable/import \
  --config /operator/selected/qualification.json
```

The existing OS-owned lock and atomic JSON publisher serialize each qualification
root. Decisions, pending verification requests and source-class snapshots live in
content-addressed `q-*` batches. `STATE.json` binds the current manifest and fair
scheduler cursor. Completed verification runs have their own content-bound cache;
interrupted staging is discarded, while committed decisions/runs are retained.
Repeated identical decisions reuse the batch. Report/storage bounds stop publication
without deleting previous evidence. Model identity/binding changes require explicit
migration/new root. Resource limits, execution settings and verification budgets can
change in place; full configuration is versioned and incompatible caches are skipped.

`source_classes` is an explicit operator claim keyed by candidate key, not a model
inference. Optional `source_classes_path` points to a separately maintained JSON map
for changing attestations without changing execution policy. The map and its hash
are copied into decision batches. Unattested sources remain `unknown`; namespace,
filename, host approval and passing verification never establish natural origin.

This completes source registration, evidence qualification and route selection.
Automatic study partitioning, training, size selection and publication remain separate.

Original observations exported from a verified run are counted separately from
repair/positive candidates. Three role observations from one repair are not three
independent tasks. Their execution capture tag remains `discovery`; source partitions are preserved
separately. Legacy runs without an origin attestation remain `unknown`. A source's approval and origin
claim are never copied to another source just because its model input is identical.

Qualification captures use the `discovery` execution tag. That tag does not replace
a parent's producer partition: derived reference decisions separately retain the
parent split and the capture split. Legacy verified runs without the recorded
parent split remain `unknown` and require explicit partition-lineage resolution.
A held-out source cannot become training data just because it was re-executed.

## Validation of this implementation

A controlled replay of one existing compact-DSL repair case was run with frozen
Qwen2.5 1.5B Q4_K_M weights, 24 GPU layers and f16 KV. All three responses parsed
and terminated at EOG. The baseline and control selected `statistics.describe` and
failed the existing operation verifier. The conditioned response selected
`data.aggregate`, grouped by `region`, and requested `sum amount`; it passed.
This qualified one repair relation and recorded three original FFN observations,
not four independent tasks. No fitting or production activation occurred.

A subsequent tick reused the bound proof without executing the model. Changing a
cached inline verdict was rejected because it disagreed with native verification
of the stored responses. These are engineering checks on a controlled fixture,
not evidence of successful qualification of natural production repairs.

The existing worker also processed 276 historical imported records without fresh
model execution: all remained pending. Of these, 147 lacked recorded production
DSL context, 115 required typed layer-source adapters, and 14 had missing verifier
references. Restart reused the same decision batch. None became training-ready.
