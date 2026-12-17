# ADR 0013: Bounded continual learning of existing sideband predictors

Status: first opt-in learning slice implemented; original model weights remain frozen.

## Decision

Continue training existing encoder/full-regression parameters using a proximal correction around the current artifact, with bounded original-reference replay. Keep decoder, rank and normalization fixed for this slice. Reuse existing ridge/fixed-decoder numerics, FP32 predictor artifacts and JSON research storage. Generic math receives numerical arrays only; host/capture adapters own teacher identity and reference origin.

Separate observation collection, candidate training and publication. Requests pin immutable parameter arrays once. Background training releases the writer lock; candidate saving/publication check parent identity and the pending input prefix. Atomic state publication consumes exactly the prepared observations, preserving later arrivals. Rollback restores a retained, previously published parameter/replay/RNG snapshot. Unpublished candidates cannot be activated through rollback.

Default budgets are 64 reservoir observations, 16 replay samples, 32 pending observations and four retained versions. Model parameter bytes stay constant. Replay/history/storage bytes are reported separately. Recent-event deduplication is bounded. An overloaded pending queue rejects rather than silently discarding data. Original model files are never optimizer inputs or output paths.

See the [component/API/CLI contract](../continual-sideband.md). This introduces no daemon activation policy, production database or automatic model-inference patch. A host invokes the component at request boundaries or through its own background scheduling.

## Evidence

Both ALC CTests pass, including 72 Python cases, and type checking passes. Added contracts exercise weighted proximal equations with a nonorthogonal decoder, replay versus a no-replay numeric control, import equivalence, stable request snapshots, restart, exact rollback, stale candidates, parent changes during training, partial publication failure, corruption, deduplication and resource bounds.

Integration covers eight existing Qwen artifacts: geometric full/rank4/rank8 for Qwen3 L0 and Qwen2.5 L14 plus each previous rank8 context-weighted artifact. Each imports an exact version0, seeds replay with eight original fitting observations and processes two batches of four. All eight produce two new versions. Old request predictions remain exact; parameter bytes, decoder and normalization stay unchanged. Restart and rollback are exact. All input artifacts and capture files remain unchanged. The run takes 81.362 seconds, with zero native/model executions.

For the rank8 geometric integrations, current predictor parameters remain 73,764 bytes (Qwen3) and 110,628 bytes (Qwen2.5). With eight retained observations, serialized replay JSON is 491,053 and 711,634 bytes; three-version stores total 1,684,955 and 2,449,402 bytes at the recorded checkpoint. These are storage accounting examples, not just model parameter size or production latency measurements.

The observations were already used in original predictor fitting. This establishes operational updates/replay/version semantics, not new knowledge acquisition or held-out behavior gains. No expensive reference capture or sensitivity sweep is repeated. The original model is still required to provide the internal activation input/reference behavior; this is not a standalone student.

## Remaining work

A production observer/request-boundary connection, long-stream independent forgetting/drift/behavior evaluation, explicit capacity growth and decoder migration, tighter packed replay storage if justified, and standalone input/output remain separate activities. Replay reduces forgetting in the known numerical control; no universal forgetting guarantee or behavior acceptance threshold is claimed.
