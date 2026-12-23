# Learned-correction preservation before Pareto selection

## Change

The existing repair/consolidation study now measures learned-correction
preservation before its Pareto selection. Smaller representations are rejected
when they lose protected behavior beyond configured limits; a larger feasible
representation can remain selected. No candidate meeting all limits means no
approved replacement. Independent final evaluation remains a veto of the locked
choice, not a source for selecting alternatives.

The default preservation policy for consolidation, or for a later study carrying
registered protected cases, is:

```json
{"max_lost": 0, "max_unknown": 0, "min_coverage": 1.0, "max_cases": 128}
```

Ordinary studies can explicitly request the same policy with `preservation`.
Counts and coverage can be configured. Budget overflow is explicit and never
silently prunes the protected set. Coverage is known semantic verdicts divided
by declared protected cases. A known incorrect result is a loss even at complete
coverage. Empty scope is explicitly recorded as zero cases, not proof about all
past knowledge.

## Existing framework integration

- `evaluation/preservation.py`: policy, candidate/scope-bound receipts and replay
  transition checks. It contains no task answers or numerical predictor logic.
- `learning/preservation.py`: registers actual verifier successes, checks all
  candidate representations and retains selected successes in repair replay.
- Existing `NativeStreamEvaluator`/host semantic verifier supply observations.
  Shared candidate artifacts reuse measurements. Selected observations are reused
  by subsequent training diagnostics rather than running identical checks twice.
- Existing `select_growth` excludes preservation-ineligible points before the
  generic Pareto algorithm; calibration still chooses among eligible points.
- Existing qualification proof admission restores persisted protected cases for
  later jobs. Failed restoration remains an unknown case in the scope. Training
  revisits are not relabeled calibration or held-out generalization data.
- Existing version preparation and publication recheck candidate identity,
  receipt contents and retention of parent registrations. A stale receipt or
  missing protected case cannot authorize a different representation.

Observed successes among the current candidate pool can provisionally enter the
preservation scope, preventing size selection from erasing a just-demonstrated
correction. Only the chosen representation's observed successes become new
persistent registrations. Relaxed loss limits do not erase older registrations:
known losses remain visible on later jobs.

Protected registrations are independent of reservoir sampling and survive with
existing replay/RNG state, immutable versions, restart and rollback. They store
source descriptors and proof bindings; no parallel learner/store or new oracle
is introduced. No namespace-based separation is added.

The publication boundary also closes a bypass: numerical reference updates can
be prepared as before, but publishing over a version with protected corrections
requires fresh preservation validation. The prepared manifest marks this
requirement. Such validation is not automatically executed inside numerical
training. Original weights and production activation remain unchanged.

## Evidence reuse on the actual Qwen candidate

Reused the already recorded native continuation and semantic-oracle receipts
from the December 23 consolidation diagnostic. No model was rerun, and no new
teacher answer or calibration case was synthesized. This remains one previously
consumed, controlled training case whose authored baseline deliberately requested
inspection; its registered semantic contract requests grouped totals.

| Existing candidate | Rank | Parameter bytes | Lost protected corrections | New gate |
|---|---:|---:|---:|---|
| Grown | 9 | 122,920 | 0 | eligible |
| Refactored | 9 | 122,920 | 0 | eligible |
| Pruned | 8 | 110,628 | 1 | rejected |

The rank-nine responses used:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount total_amount
group_by: region
```

The rank-eight response used:

```text
open! statistics.describe
dataset: dataset://local/sales
```

All responses parsed; the semantic verifier distinguished the lost aggregation
correction. Size-only Pareto selection among preservation-eligible candidates
retained rank nine. This diagnostic is not a new independent calibration study,
a production promotion or evidence of generalization to several learned tasks.
The full study path still requires its separate configured calibration and final
validation stages.

## Verification

194 Python/numerical/integration tests passed, zero skips. Twelve focused CTests
passed, including the new preservation suite. CMake configuration and diff
whitespace checks passed. No C++ implementation changed in this increment.

The fifteen new tests cover keeping a larger representation, unknown/missing
coverage, configurable loss limits, scope budgets without silent eviction,
registration only after observed success, receipt/representation/policy binding,
source mutation, forecast rejection, preselection ordering and final-set
separation, native proof-admission reuse, version-bound registries, and rejection
of an unvalidated reference update at publication. Numerical orchestration
fixtures are explicitly not model-quality evidence.

## Limits

Older replay rows without successful-case registrations cannot prove acquired
behavior and are marked unresolved; strict approval blocks rather than inventing
success or claiming complete historical coverage. Newer registrations whose proof
files change or disappear similarly become unknown. Recoverable proof references
must remain available for automatic revalidation.

The protected set is finite and declared. Passing it does not prove preservation
of all model knowledge or independent generalization. Functional sensitivity
weighting remains separately gated, and this work does not establish full-token
native quality, inference acceleration or multi-task knowledge condensation.
