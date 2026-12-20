# Continual learning for existing sideband predictors

This opt-in component continues training an existing FP32 sideband artifact. It does not initialize a new student from random weights, modify a GGUF model, or enable approximation in the daemon. The first slice keeps the latent rank, decoder, input normalization and target mean fixed, updating the encoder (or full-regression matrix) from original-reference activation pairs and bounded replay.

## Ownership and reuse

- `numerics/incremental.py`: generic proximal updates using existing ridge and fixed-decoder latent regression. Inputs are matrices and weights, with no task/model/case logic.
- `learning/replay.py`: deterministic reservoir retention and bounded replay sampling.
- `learning/sideband.py`: reference binding, version-pinned request snapshots and the observe/prepare/publish lifecycle.
- `artifacts/sideband_store.py`: existing JSON/NPZ artifact conventions, immutable version directories, atomic state publication and bounded retention. This is the research artifact lifecycle, not another production database or FlyDelta artifact type.
- `runtime/reference_learning.py`: verified original-reference capture adapter. It bypasses historical capture caching for live/replaced captures and verifies that capture files remain unchanged during reading.
- `continual_sideband.py`: repository CLI over the same component, not a second trainer.

## Update objective

For frozen normalization and decoder D, the compact update is:

    min_A sum_i w_i ||X_i A D - Y_i||^2 + lambda ||A - A_previous||_F^2

X contains normalized reference inputs and the existing regularized bias coordinate. Y is the reference FFN residual minus the fixed target mean. Weights have mean one. The solver fits a correction to the current encoder with the existing numerical primitive; previous parameters are the prior. Full regression uses the analogous ridge correction. Export and prediction remain FP32-compatible with existing artifacts. Callers may provide positive observation weights; functional weights or sensitivity measurements are not automatically regenerated.

The fixed decoder keeps the same latent axes and parameter budget. A new component of behavior outside its output span cannot be learned by this update alone. The initial reference-only updater keeps capacity fixed. The later [registered repair lifecycle](background-learning.md) permits explicitly budgeted append-only decoder/rank growth; normalization stays fixed.

## Lifecycle

1. Import an existing artifact as version 0, with its teacher/model/boundary binding and seed reference observations. Parameter arrays remain exact; no training occurs at import.
2. A request opens a snapshot once and uses that version throughout its lifetime. The snapshot owns readonly parameter arrays, so later publication or version-file pruning does not change it.
3. Append trusted original-reference observations. Nonfinite data, wrong model/boundary bindings, and observations marked as sideband/approximation output are rejected. No expected-answer filter is used; an original model's incorrect answer is not automatically excluded from mathematical learning.
4. Prepare an update using queued fresh observations plus a bounded sample of older observations. Numerical training occurs outside the writer lock. Publication remains separate.
5. Publish only if the parent version and consumed pending prefix still match. Newly queued observations survive publication. Stale candidates cannot overwrite a newer active version.
6. New requests see the new version. Existing request snapshots retain their old one. Rollback restores a retained, previously published parameter/replay/RNG snapshot; an unpublished candidate cannot bypass publication through rollback.

`update()` is a convenience for prepare followed by publish. The host chooses request-boundary/background scheduling; the library does not create its own daemon, timer or worker runtime. No task-quality threshold is invented. Publication changes only this research sideband's current pointer, not production inference policy.

### API

```python
from learning.sideband import ContinualSideband

learner = ContinualSideband.create(
    store_directory, existing_artifact_receipt, reference_binding,
    seed_observations=older_original_reference_events,
)
request = learner.open_request()
delta = request.predict(original_boundary_input)

learner.observe(new_original_reference_events)
candidate = learner.prepare_update()  # can run in a host-owned background worker
if candidate is not None:
    learner.publish(candidate)
# request still uses its original version; the next open_request sees the new one.
```

A live observation has `id`, `before`, `after`, optional positive `weight`, and `source`. Source includes `kind: original_reference` plus the bound `model_sha256`, architecture, FFN layer, operation `ffn_residual` and width. A trusted host owns truthful reference-origin metadata and selecting unmodified teacher execution. Direct metadata is not a cryptographic proof of origin. The capture adapter validates existing completion/provenance and model bindings; task labels never enter numerical training.

An existing NPZ alone does not encode teacher identity: the host must bind the correct artifact to its reference model at creation. Subsequent mismatched observations are rejected. Original-model weights are not passed to the optimizer and the trainer has no write interface to them.

### CLI

With the repository on Python's module path and NumPy available:

```sh
python3 pocs/agent/alc/continual_sideband.py init STORE \
  --artifacts OFFLINE_STUDY/learner-lock.json \
  --scope q3-gpu-L0:r8 --candidate geometry \
  --reference ORIGINAL_TRAIN_CAPTURE --layer 0

python3 pocs/agent/alc/continual_sideband.py observe STORE \
  --reference NEXT_ORIGINAL_CAPTURE --split train
python3 pocs/agent/alc/continual_sideband.py prepare STORE
python3 pocs/agent/alc/continual_sideband.py publish STORE v00000001
python3 pocs/agent/alc/continual_sideband.py status STORE
python3 pocs/agent/alc/continual_sideband.py rollback STORE v00000000
```

`update STORE` combines prepare/publish. Capture learning defaults to the `train` partition; other partitions or scenario subsets require explicit caller selection. Held-out research cases must not be quietly reused as learning data. Live hosts should assign immutable event identities. Re-ingesting the same recent or still-retained replay event is a no-op; deduplication is deliberately bounded, not an unlimited exactly-once event ledger.

## Budgets, restart and integrity

Defaults are 64 replay observations, 16 replay samples per update, 32 pending observations and 4 retained versions, with lambda 0.01 and seed 113. These are configurable operational budgets, not behavioral acceptance limits. A full pending queue rejects a batch atomically; the host can train/drain and retry. Reservoir/RNG state is stored per version for deterministic restart. Recent deduplication keys are bounded to four times replay capacity plus pending capacity. Version retention includes prepared versions; rollback is available only for retained published versions.

Predictor parameters, replay data and the full version history have different sizes. Status reports resident parameter bytes, current serialized replay bytes and total store bytes separately. Replay currently uses bounded JSON records; it is larger than packed FP32 arrays. Per-request snapshots retain only the loaded predictor arrays, although opening a snapshot performs bounded storage validation. Training/replay/history overhead must not be described as just the compact encoder's byte count.

A directory lock serializes short store operations; training releases it and checks for parent changes before saving a candidate. State publication is atomic at process/file-replacement level. A stopped writer can leave a lock or unreferenced staging/version files. Recovery requires the host to establish that no writer is active before removing a stale lock; there is no automatic unsafe lock stealing. This PoC does not establish power-loss durability across filesystems. In-memory request snapshot concurrency remains a host resource budget.

Each version includes parameter and replay hashes, parent identity, fixed config binding and training diagnostics. Current configuration/manifests/arrays are checked before use. Rollback restores learning state as well as predictions. Original input artifacts and source captures are never overwritten.

## Validation and remaining work

Contract tests cover the proximal objective (including a nonorthogonal decoder), replay against a no-replay numerical control, import equivalence, stable request snapshots, restart, rollback, stale candidates, concurrent parent changes, queue/history/replay bounds, deduplication, reference-origin rejection, publication failure, corruption and refreshed captures.

The integration run uses eight existing Qwen predictor artifacts: both model/layer scopes, compact ranks 4/8, full regression references and the previous rank 8 context-weighted artifact. Each imports an exact version 0, seeds replay with eight saved fitting observations and processes two batches of four. It verifies updates, unchanged parameter bytes/decoder/normalization, old-request stability, restart and exact rollback. Source artifacts/captures remain unchanged. No model execution is needed.

Those sixteen fitting observations were already used in the original predictor training. This verifies operational continual-learning mechanics, not new knowledge acquisition, held-out behavior gains or absence of forgetting. Long-stream independent evaluation, capacity growth, broader representation updates, a production observer/request-boundary connection and standalone input/output remain separate activities. The current predictor still takes original-model internal activations.

The [registered stream comparison](continual-stream-protocol.md) also supports `replay_sample=0` as an explicit no-replay control. Zero disables replay sampling during fitting; it does not discard the retained reservoir or remove the proximal prior. Default replay sampling remains unchanged. [Measured results](results/2026-12-17-continual-stream.md) must not be inferred from reconstruction loss alone.
