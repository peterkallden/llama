# Latent refactoring and first consolidation diagnostic

## Implementation

Implemented a shared thin-QR/core-SVD primitive for algebraic refactoring,
numerical-rank merging and requested-rank pruning. It also supports empirical
input weighting and a fixed SPD output metric. No dense composed weight matrix
is constructed. The core SVD for the Qwen rank-nine candidate is 9 by 9.

Consolidation candidates enter the existing repair stream alongside unchanged,
fixed-update and grown candidates. Existing native behavioral evaluation and
Pareto selection choose using calibration, then locked final validation can veto
without selecting a fallback. Statistical inputs come from fitting/replay only.

Accepted studies use `prepare_consolidated` in the same version store. The old
append-only preparation contract remains unchanged. Version manifests bind
representation identities, parent/rank/size, per-step numerical reports,
selection and fresh candidate-bound validation. Calibration is not inherited.
Pinned requests, replay, restart, publication, recovery and rollback are reused.
Subsequent updates inherit a composed-function prior. Tests also cover that the
unchanged runtime exporter reads the published restructured rank correctly.

Functional-metric mathematics is implemented and numerically tested. Automatic
functional study integration is deliberately not enabled: it needs a validated
sensitivity-metric adapter. The current ordinary job path rejects that request;
it does not quietly substitute an unweighted metric.

## Verification

- 179 Python/numerical/integration tests passed, zero skips.
- 11 focused CTests passed, including the two new suites and existing native
  admission, selection, interaction, configuration and reference-input seams.
- CMake configured successfully and `git diff --check` passed.
- No C++ numerical/runtime implementation changed in this phase; the native
  diagnostic used the existing compiled continuation and semantic verifier.

Tests include dense independent mathematical controls, rank-deficient/zero
maps, weighted truncation, general-basis and balanced-refactor next-update
invariance, explicit legacy-prior noninvariance, multiple grow/merge cycles,
version publication/rollback, invalid/stale evidence, idempotent background
recovery and final-validation rejection. Numerical lifecycle fixtures are not
language-model learning evidence.

## Actual Qwen diagnostic

Model: Qwen2.5-1.5B-Instruct-Q4_K_M; FFN layer 14, width 1536; existing frozen
original model and GPU native continuation framework. Reused the existing grown
candidate and captured activations from the December 20 positive-repair study.
No new source cases or teacher outputs were fabricated.

This is one already-consumed, controlled training case, **not an independent
held-out result**. Its original authored baseline explicitly instructed a wrong
inspection action; the registered semantic contract asks for total amount by
region. The experiment tests retention of that previously learned correction,
not a newly discovered natural failure or generalization.

| Candidate | Rank | Parameter bytes | Relative operator deviation from grown parent | Registered contract |
|---|---:|---:|---:|---|
| Existing grown | 9 | 122,920 | 0 | pass |
| Algebraic refactor | 9 | 122,920 | 3.5492341e-8 | pass |
| Algebraic truncate | 8 | 110,628 | 0.22571024 | fail |

Numerical rank was nine at the declared relative tolerance 1e-8. There was no
numerical rank redundancy to remove from this particular candidate.

Both grown and refactored predictors produced:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount total_amount
group_by: region
```

The rank-eight candidate produced:

```text
open! statistics.describe
dataset: dataset://local/sales
```

All three responses parsed, terminated normally, and were checked with the
existing native semantic verifier. Pruning saved 12,292 parameter bytes (10%)
but lost the learned aggregation correction.

### Why reference KL alone is insufficient

| Candidate | Endpoint logit RMSE vs original | KL(original || candidate) | Contract |
|---|---:|---:|---|
| Existing grown | 0.28355185 | 0.0007838001 | pass |
| Refactored rank 9 | 0.28735050 | 0.0007036264 | pass |
| Pruned rank 8 | 0.74810729 | 0.0006198808 | fail |

Here the original model produced the inspection action. A lower reference KL
therefore does not establish retention of the learned correction. These are
observed endpoint metrics against the original, not distances to the grown
parent or semantic quality scores.

The tiny stored-factor operator deviation did not yield identical native
logits. The same correct tool call was retained. This observation does not
isolate whether quantization, execution rounding or downstream amplification
caused the logit difference; no numerical-equivalence certificate replaces
native behavioral validation.

After applying the same next reference batch with the function prior, the
refactored and unrefactored candidates differed by 5.0112461e-8 in relative
composed-operator norm. That is a cached-activation numerical result, not a
second independently verified model-learning task.

The native controls reported exact cached-original logits and exact identity
replay/response agreement. Original predictor artifacts were unchanged. No
production version was prepared, published or activated by this diagnostic.

## Remaining evidence

The integrated path can now run repeated grow/consolidate studies on qualified
sources. Still unproven are retention of several independent newly learned
abilities after shrinking back to the original budget, full-trajectory native
replacement quality after consolidation, and inference speed benefit. A
validated functional-metric adapter is still needed before sensitivity-weighted
consolidation can enter ordinary studies. JEPA dynamics and a separate knowledge
component remain outside this phase.
