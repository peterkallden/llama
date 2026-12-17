# Code ownership and stable research entry points

The responsibility refactor preserves numerical formulas, frozen predictor formats, native JSONL schemas, existing CLI entry points and historical producer provenance. It does not change task definitions, candidate budgets, acceptance policy or production activation.

## Responsibilities

| Location | Ownership |
|---|---|
| `numerics/linear.py` | Ridge, linear dynamics, representation statistics and the existing fixed-target optimizer. No files, models or cases. |
| `functional_condensation_math.py`, `sample_weighted_projection.py`, `sensitivity.py` | Existing generic numerical algorithms. Their ridge dependency points directly to `numerics`, not an experiment. |
| `artifacts/captures.py` | Capture record validation, original producer checks, endpoint/token extraction and `ReferenceCapture`. Reading reference states requires a model identity, not a legacy baseline fit. |
| `artifacts/predictors.py` | FP32 predictor export/load, artifact validation, resident parameter bytes and prediction. |
| `artifacts/provenance.py` | Content digests, JSON output, recursive source snapshots and frozen binding verification. |
| `runtime/probe_protocol.py` | Existing frozen-predictor probe encoding for the bounded downstream experiment. Caller supplies cases and choice tokens, not a task oracle inside numerical code. |
| `runtime/native_process.py` | Serial native process invocation, current producer identity, source snapshots and completion receipts. |
| `evaluation/native_records.py` | Native JSONL record validation and summary assembly. |
| `evaluation/records.py` | Saved-report verification against its original producer receipts and raw observations. |
| `evaluation/observations.py`, `evaluation/impact.py` | Per-frame response adapters, radial curves and explicitly estimated impact. Whole-error forecasts take error norms directly, rather than inventing projected-error observations. |
| `evaluation/answers.py` | Task scoring, original-answer transitions and expanded A/B answer audit; external verifier supplies truth. |
| `evaluation/representations.py`, `pareto.py` | Actual measured candidate metrics followed by generic size/objective/constraint analysis. |
| `native/replay-session.h/.cpp` | Model-bound decode, prefix restoration, checkpoint bytes, rewind controls, reference continuation and applied patch lifetime. |
| `functional.cpp` | Native CLI/probe decoding, verified architecture/capability checks, experiment orchestration and JSON encoding around replay sessions and numerical callbacks. |
| Root study scripts | Explicit historical/current experimental workflows and case adapters. These remain established CLI entry points; they are not a second runtime or numerical implementation. |

## Stable names during migration

Existing modules re-export moved functions where older studies and tests already import them. For example, `experiment.ridge`, `conditioning.source_run`, `functional.summarize` and `condensation_validation.predict` resolve to the responsible implementation or a small argument-compatible wrapper. These are stable facades, not copied algorithms or fallback execution paths.

The newest `context_compression.py` and `context_downstream.py` use reference, predictor, provenance and runtime/evaluation modules directly. The old baseline-error helper remains an explicit historical adapter: it reads a reference capture and then computes archived baseline errors. It no longer owns reference reading.

The answer-level analysis is now reproducible from the repository:

```sh
python3 pocs/agent/alc/answer_audit.py STUDY_DIRECTORY NEW_REPORT.json
```

This only reads saved observations and validates their original case/producer bindings. It reports chosen offered alternatives, not free-generated completions.

## Source identity and old experiments

New snapshots include relative paths for owned submodules, native source files and existing root files. Bytecode/cache files are excluded. Existing source-map keys remain valid; their producer snapshots and input data are never rewritten to match a new code layout. Old receipts are verified against the old registered producer, while a new process or analysis owns its own source identity.

The distinction matters because a structural move changes source and executable hashes without implying changed mathematics. Saved artifacts are compared by exact FP32 parameter arrays and resident bytes; NPZ archive hashes can differ solely due to archive metadata. New execution receipts must use the current executable hash, not silently rewrite an old producer receipt.

## Verification boundaries

Refitting the saved offline slice is compared with all eighteen original FP32 predictors, diagnostics and forecasts. Probe serialization is compared byte-for-byte before model execution. Recorded answer audits and measured Pareto outputs from three historical study schemas are replayed unchanged.

Because native lifecycle ownership changed, bounded model-backed checks reuse the original downstream probes and a retired four-frame sensitivity profile per model. The rebuild-prefix mode is also checked against the checkpoint path on a retired Qwen3 context. This is refactor equivalence verification, not new research evidence or a repeated sensitivity sweep. Full historical source/result bindings remain unchanged.

The first cleanup intentionally does not rewrite every historical driver, introduce a universal workflow framework, replace verified model-capability checks, or build production knowledge persistence. Root studies can be migrated as their responsibilities change. General numerical code remains independent of models, benchmark identities and expected answers.

## Continual-learning extension

`numerics/incremental.py` reuses existing solvers for proximal updates. `learning/sideband.py` and `learning/replay.py` own the learning/version workflow and bounded replay; `artifacts/sideband_store.py` owns JSON/NPZ publication and retention. `runtime/reference_learning.py` adapts verified original-reference captures. `continual_sideband.py` exposes the same component through a CLI. See [the lifecycle contract](continual-sideband.md).
