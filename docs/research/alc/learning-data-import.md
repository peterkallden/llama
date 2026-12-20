# Shared ALC learning-data import

The first data-ingestion slice stages material for **one shared ALC**, regardless of source namespace. Namespaces, projects and sessions are provenance fields; the importer never creates per-namespace learners, filters families by namespace or assigns evaluation partitions from namespace. This is an operator-invoked offline import of explicitly selected local sources, not a change to daemon resource authorization.

## Existing sources and responsibilities

- `runtime/material_sources.py` reads the existing offline worker bundle (`corpus.jsonl`, `corpus-manifest.json`, optional `job.json`) and the existing Cozo-backed resource catalogue and content-addressed blobs. Cozo SQLite sources are opened read-only for a consistent SQLite online backup. The supplied Cozo library reads the owned copy using immutable queries; no schema or source-store writes are issued.
- `artifacts/learning_material.py` normalizes source records, preserves approval/objective/partition/provenance, resolves context and verifier references within their source catalogue, and reports blocked material. Resource URI counters from different catalogues are never implicitly joined. Missing references are not guessed. One semantic family remains global across namespaces.
- `import_learning_data.py` atomically publishes a bounded immutable material dataset and manifest, with source snapshots, input bindings and an inventory. It refuses to overwrite an existing output. No numerical primitive, sideband trainer, growth mechanism or production inference path is changed.

The corpus reader verifies the producer's existing FNV identity, corpus/job binding, candidate coverage, split counts, replay and held-out exclusions. SHA-256 bindings independently identify the bytes read. Source candidate approval remains **producer-declared approval**, not a new independent verifier decision. SFT/DPO text is preserved as text; these rows are not silently converted to ALC residual observations. A family or exact prompt crossing producer train/evaluation partitions is rejected.

The resource reader verifies content-addressed blob hashes and expiry and bounds files, snapshots, catalogue rows, payloads and output. It imports the existing `flydelta_teaching_relation`, `flydelta_concept_trajectory` and `flydelta_positive_capture` resource purposes. Metadata differences between legacy resource descriptors and payload scopes are retained for diagnosis, not used as namespace gates in this shared importer. Unknown/unresolved material remains unavailable with a reason; the importer does not rewrite provenance to make it eligible.

## Output contract

`material.jsonl` contains `alc-learning-material.v1` records with source identity/reference, the original source payload, source scope, semantic group, producer partition/status, resolved text contexts and verifier where available, model identities, issues and explicit remaining requirements. Types distinguish text SFT/DPO, teaching relations, layer-input contrasts and positive layer-input observations.

`manifest.json` binds the output and source receipts, records `alc_topology=single_shared`, and summarizes records, kinds, source namespaces and semantic groups. `available_for_study` means readable source material with its required referenced payloads, **not approval to train**. Positive-only records retain their original semantics and require explicit admission for any later learning objective. Fields absent in legacy model identities stay absent.

FlyDelta trajectories are different-context layer-input states. They cannot be relabeled as before/after the same FFN operation. The current continual trainer needs original-reference same-execution FFN captures; semantic teacher/student pairs need a separate explicit target contract. Consequently this first import does not claim `residual_training_ready`, execute training or create an active learner. Resource material without producer partitions remains `unassigned`; no random split, acceptance limit or automatic selection is invented.

## CLI

```sh
python3 pocs/agent/alc/import_learning_data.py OUTPUT \
  --offline-bundle EXISTING_JOB_BUNDLE

python3 pocs/agent/alc/import_learning_data.py OUTPUT \
  --cozo-library /path/to/libcozo_c.so \
  --resource-catalogue /path/to/resources.cozo /path/to/resource_blob_root
```

Both source options may repeat in a single import. Defaults bound rows to 10,000 and file/output bytes to 64 MiB, with 4 MiB per resource. These are configurable operational bounds, not behavioral acceptance thresholds. No model or NumPy dependency is needed for the importer.

## First actual import

Two existing agent resource catalogues were inspected through owned snapshots. The older catalogue has 2,058 resources and supplies 276 selected FlyDelta material records; the other has five resources and supplies no matching material. The combined pool contains:

| Material | Imported records | Readable for study |
|---|---:|---:|
| Teaching relations | 161 | 147 |
| Layer-input contrast trajectories | 106 | 106 |
| Positive layer-input captures | 9 | 9 |
| Total | 276 | 262 |

The 147 readable relations comprise 138 baseline/conditioned/control context triples and nine positive-only conditioned contexts. Fourteen relations retain an unavailable verifier reference and are explicitly blocked. All numeric trajectories/captures have width 1,536. The pool spans eleven declared semantic groups and both `concept-synthesis-smoke` (256 records) and `local` (20 records) source namespaces. None is filtered or given a separate ALC instance on that basis.

This is historical model/smoke material, not 276 independent natural user examples or a new generalization dataset. All 276 records retain `unassigned` partitions. No existing offline worker corpus was found in the inspected agent roots; offline import interoperability was instead verified using clearly separate C++ producer fixtures for SFT and DPO, including UTF-8 input. Those fixture rows are not included in the actual dataset.

The imported dataset is saved as `alc-learning-data` in the chat's outputs, with a matching downloadable archive and summary. Original catalogues and blobs remain source inputs. No original model weights or model execution are involved.

## Verification and next boundary

Twelve new model-free contract tests cover import/source integrity, native bundle bindings, atomic failure, duplicate handling, grouping/split leakage, preserved source status, missing/expired/corrupt resources, bounded reading, namespace-independent reference resolution and one shared family across namespaces. Python discovery passes 147 test executions (including pre-existing imported test classes), both ALC CTest targets pass and type checking passes. The actual catalogue import and C++ SFT/DPO producer interoperability also complete.

Next consume this material through a correctly typed teacher-data adapter: explicitly select study partitions, bind an exact frozen teacher execution and produce same-operation residual targets or an explicitly defined semantic target. Do not treat staged data as already trained knowledge. Capacity growth remains a separate activity.

## Repeated collection

Use `--previous-import PATH` when publishing a refreshed immutable import from
current catalogues. The existing importer and material format are reused; there
is no additional database or namespace-specific learner. Prior manifest/material
hashes bind the retained snapshot. Original producer partitions stay unchanged.

Resource examples are identified by their source catalogue, resource reference
and original scope, rather than the changing SQLite backup hash. Repeated
snapshots retain observation receipts and count the source once. Separate source
catalogues are never joined by coincident resource counters. Previously captured
complete material survives later resource expiry; late contexts can complete an
incomplete observation. Conflicting immutable payloads, contexts, verifier data,
model identity or partitions fail the refresh. Combined row/byte bounds still
apply, and publication uses the existing atomic import directory rename.

This is incremental collection, not continuous production training. Existing
repair qualification, explicit study partitions, native verification, replay,
bounded representation growth, calibration/Pareto choice and version publication
remain separate stages. A new import alone never admits a repair or activates a
predictor. Natural source classification cannot be inferred from namespace or
host approval.

## Automatic collection through the existing worker

`llama-agent-adaptation-worker --watch` can invoke a configured material collector
before processing queued training jobs. This reuses the existing offline worker,
subprocess wrapper and polling loop. There is no second daemon, event database or
namespace-specific learner. The daemon already persists FlyDelta source relations
in the existing resource catalogue; committed catalogue changes are the durable
input feed. The collector does not need to hold an inference context or model.

Copy `material-collection-config.example.json` and select explicit source paths,
the existing Cozo library, an owned output directory and storage bounds. Relative
paths resolve against the configuration file. Then start the existing worker:

```sh
llama-agent-adaptation-worker --queue /operator/selected/worker-queue \
  --watch --poll-seconds 5 \
  --collection-command /operator/selected/python3 \
  --collection-argument /checkout/pocs/agent/alc/collect_learning_data.py \
  --collection-argument --config \
  --collection-argument /operator/selected/collection.json \
  --collection-timeout-seconds 60
```

The command and every argument are operator configuration, passed as argv without
shell expansion. No source text controls the command. Collection log output is
bounded to 64 KiB and each invocation has a deadline. Watch mode retries failed
ticks while retaining the current material and continuing normal queued work.
No collection command means unchanged worker behavior.

The collector follows changes to the explicit databases, SQLite WAL/rollback
journals and offline bundle files. File hashes are change hints, not substitutes
for consistent snapshots. It uses the existing importer and its cache merge.
Periodic retries handle late blobs or references even without a database change.
Unrelated changes and repeated snapshots do not publish duplicate material.

An OS-owned single-writer lock is released on process death. Completed imports
are immutable `vNNNNNNNN` directories; an atomic `STATE.json` binds the current
manifest. `runtime.material_collection.current_import(root)` resolves that pinned
import for existing qualification/study consumers. An interrupted scan or version
rename is recovered without advancing the last complete pointer. Configuration
identity is fixed for the collection root; changes require explicit migration or
a new root. Source and output directories must be separate.

History is retained because prior-import hashes bind earlier evidence. Configured
history/storage bounds stop publication with an explicit error and keep the last
complete version; this slice does not silently prune provenance. The retry period
is not an event count or a training threshold. Current material remains unassigned
until the separate study/admission steps qualify it. Collection never enqueues
training, changes model weights, selects a predictor or activates an approximation.

A small `PREPARE.json` publication intent distinguishes a known interrupted rename
from missing/corrupt state. Only the exact unpublished version recorded there can
be cleaned automatically. Unaccounted versions require explicit recovery and are
never erased just because `STATE.json` is missing. SQLite snapshot connections
are explicitly closed each tick, including the owned hot-journal recovery path.
