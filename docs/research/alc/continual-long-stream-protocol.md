# Longer continual stream: registered implementation

Status: measured study complete; see [results](results/2026-12-17-continual-long-stream.md) and [decision 0015](decisions/0015-twelve-update-stream.md). This follows the completed short reused-data stream study, not a production integration.

## Fixed design

`pocs/agent/alc/continual_long_stream.py` has separate `register` and `run` commands. Registration writes cases, exact base predictor/binary/model/input/source bindings and a protocol digest before any new model execution. Run refuses changed bindings or a previously started destination. Failed runs are preserved for diagnosis; there is no implicit resume or overwrite.

Defaults are twelve updates of eight references (96 total), 32 evaluation contexts, the previous fitting 16 as seed/retention cohort, reservoir 16, replay sample eight, four operational versions, and seed 113. Rank-8 predictors, decoder, normalization and parameter budgets remain fixed. The original model weights are frozen. No replay uses sample zero; proximal sum-loss penalties scale with training row count to match mean-loss prior strength 0.00125. Registration permits 4–64 updates and batch sizes 1–16; no outcome-driven configuration change is allowed within a registered study.

Fresh authored contexts use numeric ranges beginning at 2000 (stream) and 5000 (evaluation) in the existing eight task families. Registration checks prompt disjointness against supplied previous train/calibration/evaluation cases. These are new numeric contexts, not independent task families or a comprehensive audit of every historical run. Base700 remains reserved. The learner receives only reference activations, provenance and uniform weights, never expected answers. All stream order and splits are fixed before observation; evaluation32 is never ingested.

## Execution and lifecycle

Reuse the existing observer, capture-only process, validated capture reader, original-reference learning adapter, continual learner, version store, native continuation engine, answer audit and actual measured Pareto evaluator. No generic numerical, trainer, original-model or daemon change is needed.

Capture shards have at most 32 contexts. Each capture requires exact disabled/observed logits. Each update exercises prepare without premature activation, publication, reopening the store, a rollback to the immediately preceding published version and a rollback roundtrip to the new version. Parameters and replay/RNG state must restore exactly. An earlier pinned request remains unchanged in the long-stream integration test. Store status records active predictor bytes, replay bytes, full operational store bytes and update/lifecycle time. The research archive copies every checkpoint and replay receipt before operational garbage collection; archive growth is separate from the bounded live store.

All models/methods/checkpoints finish training before any new downstream evaluation. Native waves contain at most four stages, giving identity + frozen + eight updated arms = ten arms, within the existing limit of twelve. Every cohort/context is measured at every stage; frozen and identity rows must match exactly across waves. Old-cohort outputs and execution metadata must also reproduce the previous cached original/frozen results. Checkpoint/replay identity controls must be exact. Final source/model/binary/input/capture/artifact/state hashes are rechecked.

## Reporting and limits

Results retain every checkpoint, native report, concrete A/B answer audit, geometric MSE, actual endpoint and three reference-forced continuation KL, actual measured Pareto frontiers per cohort/stage, and costs. No winner, acceptance threshold or production activation is inferred.

Temporal summaries pool shards without counting repeated frozen controls more than once. At each stage they report old fitting contexts, ingested stream prefix, future stream suffix, the next batch before exposure, and untouched evaluation32. Full coverage is required. Next-batch outcomes at adjacent stages provide before/after exposure comparisons. Aggregate correctness and KL remain separate; exact prompts, expected answers, selected answers, corrections and regressions are retained in answer audits. These are forced A/B choices and one boundary replacement with reference-forced continuation, not free-running responses, repeated approximation or autonomous knowledge acquisition.

The completed run validates the registered bounded stream with mixed/transient output outcomes. It does not establish broader nonstationary or task-family generalization. No semantic knowledge-base claim follows from the synthetic lifecycle tests.

## Commands

Run from the repository with NumPy available on `PYTHONPATH`:

```sh
python3 pocs/agent/alc/continual_long_stream.py register MEASUREMENTS LEARNERS build-merge/bin OUTPUT
python3 pocs/agent/alc/continual_long_stream.py run OUTPUT
```

`MEASUREMENTS` is the balanced measurement study; `LEARNERS` is the context-compression artifact study. Use absolute paths for external data. Registration is read-only toward prior studies. The native run collects genuinely new references for this study and executes serially on the configured model backend; it is substantially larger than the earlier three-update diagnostic.

The first execution stopped during disabled capture: five-digit sorting fixtures exceeded the observer’s 64-token bound. No learning or downstream measurement occurred. The failed registration remains preserved. Four-digit ranges above replace those inputs in a new registration, keeping the design, case families, ordering and evaluation rules unchanged.
