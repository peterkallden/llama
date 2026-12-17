# Pareto tradeoffs and minimum-size selection

Implemented offline evaluation support; [decision record](decisions/0008-pareto-representation-selection.md). The generic algorithm is `pocs/agent/alc/pareto.py`; it has no NumPy, model, task, expected-answer or benchmark dependency. `representation_evaluation.py` adapts actual native measurements and stored parameter arrays to that API. Nothing activates an inference approximation.

## Numerical contract

Each candidate supplies a unique opaque identifier, a nonnegative integer size and named finite scalar metrics. The caller configures any number of objectives with `min` or `max` directions, inclusive lower/upper metric limits, an optional maximum size and optional ordered tie priorities. Size is always minimized. There is no inferred weighted sum, tolerance, acceptable KL or model-specific rule.

Candidate A dominates B if A is no larger, no worse on every objective, and strictly better on at least one of size or those objectives. The Paretofront contains the nondominated candidates. Equal points retain their identifiers. The implementation uses exact comparisons and an O(N²M) pairwise test, appropriate to bounded experiment candidate sets.

Feasibility and dominance are separate. Report the full-data frontier and recompute a frontier within the feasible set. A globally dominated candidate may still be the appropriate feasible choice if its dominator fails a constraint on a nonobjective metric. Never merely intersect the global frontier with the feasible set.

Selection first minimizes size on the feasible frontier. Report **all** equally small feasible frontier candidates. Resolve their remaining tradeoff only using explicit ordered `tie_break` metrics, then identifier order. The order of the Pareto objectives does not silently become a preference. Tie priorities operate on the frontier; add a metric as an objective if it should also prevent dominance.

If no candidate meets the limits, return `selected: null`, an empty smallest set and per-candidate rejection reasons. Missing objective metrics exclude a candidate from the full frontier; missing constraint or tie metrics exclude it from selection while retaining any computable Pareto point. Reasons are reported; nonfinite/malformed values, duplicate identifiers and invalid policies raise errors. Unknown policy fields are rejected. Integer sizes remain exact above floating-point integer precision.

## ALC observation adapter

The adapter compares representations only within one model/layer, dataset partition, context set, reference signature, execution configuration and horizon. It pools ranks within that scope, never model or layer scopes. Repeated copies of an identical parameter artifact become aliases only if size and observed metrics agree exactly. Identity/reference execution and diagnostic/historical arms without current candidate artifact bindings are excluded; they never become zero-byte perfect candidates.

Parameter size is the resident FP32 array byte count, including input/target means, scale, encoder/decoder and bias coefficients. Replay verifies the actual arrays and their hashes; compressed NPZ file size and theoretical factorization estimates are not representation size. Full dense regression is not minimal storage in principle; this selector finds the minimum **among measured artifacts**, not all possible factorizations or architectures.

Metrics are derived from actual comparison rows, not sensitivity forecasts:

| Metric | Meaning | Typical direction |
|---|---|---|
| `endpoint_kl` | Mean KL at the patched endpoint over contexts | min |
| `continuation_kl` | Mean of per-context mean KL over recorded future steps | min |
| `endpoint_kl_max` | Maximum endpoint KL over contexts | min |
| `continuation_kl_max` | Maximum per-context future-step **mean** KL | min |
| `continuation_kl_step_max` | Maximum individual future-step KL over all contexts | min |
| `geometric_mse` | Mean actual float32 boundary-replacement MSE, recomputed from probes | min |
| `choice_accuracy` | Externally scored authored forced-choice accuracy | max |

A bound on mean KL is not a bound on every context or token. Use the corresponding maximum metric when that is the intended contract. A missing continuation cannot be treated as zero error. Future steps follow original reference tokens after one replacement; these observations do not test repeated approximation or free-running generation.

## Configuration and integration

The checked-in `pareto-policy.example.json` is illustrative, not a default acceptance policy:

```json
{
  "schema": "alc-pareto-policy.v1",
  "objectives": [
    {"metric": "endpoint_kl", "direction": "min"},
    {"metric": "continuation_kl", "direction": "min"}
  ],
  "limits": {
    "endpoint_kl": {"upper": 0.002},
    "continuation_kl": {"upper": 0.003}
  },
  "tie_break": [{"metric": "continuation_kl", "direction": "min"}]
}
```

A metric limit may also use `lower`, for example `"choice_accuracy": {"lower": 0.625}`. Optional `max_size` is an integer byte limit in the ALC adapter. An explicitly supplied policy with empty limits requests unconstrained minimum-size selection; omission of the policy requests **frontier only**, with no selected/accepted representation.

Both `condensation_validation.py` and `measurement_transfer.py` accept `--selection-policy PATH`. They copy, validate and hash its canonical configuration into the study protocol before capture. At evaluation completion they write `representation-selection.json` and embed `representation_selection` in `results.json`. The policy snapshot must remain unchanged. Existing measurement-quality admission gates remain separate and unchanged.

To inspect completed measurements without rerunning models:

```sh
python3 pocs/agent/alc/representation_evaluation.py STUDY NEW_REPORT.json
python3 pocs/agent/alc/representation_evaluation.py STUDY NEW_REPORT.json \
  --policy pocs/agent/alc/pareto-policy.example.json
```

Replay supports the finite-condensation and measurement-transfer study schemas. It verifies case bindings, native results/probe hashes, producer source/binary receipts, recorded summary consistency, candidate artifact hashes and parameter byte counts. Historical producer binaries need not still be installed at their old paths: this is analysis of recorded measurements, not a new native execution. Existing report files are not overwritten. Original study files remain unchanged.

## Interpretation and checks

Thresholds express a caller's acceptance contract. The algorithm finds tradeoffs and chooses according to that contract; it does not invent the acceptable behavioral error. Research selection from an evaluation set is not independent validation of its winner and does not authorize deployment. Retrospective example policies are labeled as such. No model or learner weights change.

Tests cover tradeoffs/equal points, dominated and feasible frontiers, a nonobjective constraint removing a global dominator, inclusive limits, no-feasible results, max objectives, exact large integer sizes, explicit ties, missing/nonfinite data, policy parsing/freezing, scope isolation, alias consistency and actual float32 state/parameter accounting. Both existing measured studies are replayed as integration evidence; this change requires no new GPU model execution.
