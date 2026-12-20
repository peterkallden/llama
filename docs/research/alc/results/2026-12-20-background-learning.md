# Registered study and background learning integration

The existing multi-update repair study, native evaluator and Pareto selection now
have an executable session and a bounded background-worker connection. Qualified
source-to-study cohort construction remains separate. No natural-data learning
result or production inference activation is established.

## Engineering evidence

A persistent numerical simulation ran two updates through the actual fitter,
fixed/grown comparison, Pareto selector, immutable study checkpoints, final veto,
existing version store and publication. The synthetic width-two predictor grew
from rank one (40 FP32 parameter bytes) to rank two (60 bytes). A pinned old request
continued predicting `[0, 0]`; a new request predicted approximately
`[1.00964, 0.99666]`. Restart started zero new studies. Rollback restored version
zero and the next tick did not reapply the completed job. These are synthetic
numerical lifecycle checks, not LLM answers or evidence of natural generalization.

Tests also veto a failed final candidate without switching to an alternative,
recover a completed result after interruption, recover an already prepared version,
reject stale parents and changed results, preserve repair replay through subsequent
reference-only updates, and reject replay crossing the new held-out task boundary.

The actual adaptation-worker subprocess drives the collection learning hook and
persists missing-natural-data blockage without invoking training. Together with the
existing contracts, 314 Python tests and all seven selected CTests pass. Type and
diff checks pass. No C++ implementation changed and no new native build was needed.

## Actual frozen-model adapter check

One already consumed controlled Qwen2.5 1.5B Q4_K_M input was passed through the
native stream adapter with the existing rank-eight parent artifact (110,628 bytes).
Execution used 24 GPU layers and f16 KV. Original, identity, pinned retention
reference and candidate all terminated at EOG with the same parser-valid response:

```text
open! statistics.describe
dataset: dataset://local/sales
```

The existing verifier returned known semantic failure for both candidate and pinned
reference: this source case expects aggregation. The adapter correctly reported
`passed=false`, `reference_passed=false`, `parser_valid=true`. Unchanged output is
therefore not presented as a correct answer or learned improvement. This verifies
native protocol/execution/oracle wiring and exact reference controls, not new
training, growth, natural data or generalization. Original weights remained frozen.

## Remaining checkpoint

Return to producer evidence and typed source-to-study adapters. The historical
276 pending records and legacy missing partition lineage are not silently admitted.
Once independent natural train/calibration/final subjects are actually available,
the registered path can execute the multi-update study and choose by explicit
behavior/size limits. The C++ production observer/consumer connection remains a
separate checkpoint; optional publication here affects research sideband snapshots.
