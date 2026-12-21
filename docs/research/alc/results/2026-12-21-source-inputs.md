# Producer and study-input integration checkpoint

The host recording API and qualified-source study builder are implemented through
the existing FlyDelta resource publisher and offline worker. No new natural repair
corpus, learned behavioral improvement or production inference activation is claimed.

## Completed engineering path

The C++ recorder stores explicitly prepared compact-DSL generation messages,
verification schemas, concrete verifier, original references and host-attested
origin/task/family/partition. The importer retains those distinctions. Sources with
an already inserted assistant action (`host.forced_context.v1`) remain a separate
pending type, as do raw layer-input vectors without FFN target evidence.

The builder accepts approved positive-only and repair decisions, groups underlying
tasks, preserves producer partitions and uses stable task/family hashing only for
unassigned material. It emits immutable study jobs after readiness checks, reserves
their tasks, and feeds the same learning cycle through its optional `jobs_root`.
The session rechecks each source decision and native proof before deriving targets.
An identical-input cache hit never borrows another source's origin or partition.
Positive-only targets require successful original behavior, without fabricated
failed baseline/control views.

The recorder is an opt-in host publication API. It does not silently start recording
all normal chat requests. Real event producers need to invoke it while their exact
inputs and verification contracts are available. Current legacy/forced contexts
cannot be upgraded by inferring missing inputs. Thus engineering support is ready,
but continuous production generation of natural repair data is not established by
this checkpoint.

## Checks

- Affected native library, worker and daemon-seam test build passed.
- 326 Python tests passed, including an actual C++ source publication -> Python
  resource import -> qualification -> study-assessment test.
- Eight selected CTests passed, including the native source/resource seam, existing
  learning worker and collector-to-study-to-learning integration.
- Type checking and diff checking passed.
- Positive-only fitting/admission, source-bound shared-cache reuse, task/family
  isolation, producer holdouts, stable assignment, reservation/restart, corruption
  and missing-data behavior are covered without requiring new LLM executions.

The native producer fixture declares controlled origin and an evaluation partition.
Those survive import and qualification. It stays pending without a semantic native
proof; it never becomes a natural training case from its host approval alone.

## Existing data through the full worker

The real worker processed the existing 276 historical records twice through
collection, qualification, study-input construction and an idle learning cycle.
All 276 remain pending:

| Primary reason | Records |
|---|---:|
| Verification unavailable (recorded production DSL context missing) | 147 |
| Typed layer-input/source adapter required | 115 |
| Source incomplete (missing verifier reference) | 14 |

The configured study requires three natural train tasks, two calibration tasks,
two final tasks and two old retention tasks. Zero qualifying tasks are available;
no study job is emitted and no training/model evaluation occurs. Restart reuses
the same report. An isolated import of the existing 110,628-byte predictor remains
at version zero. This confirms pipeline integration and honest admission behavior,
not a successful independent natural-data study.

Next obtain exact new host-recorded events (or genuinely complete existing source
records), then let the same qualification and job builder admit them. No metadata
rewrite or synthetic paraphrase is substituted for missing natural evidence.
