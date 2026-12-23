# Versioned latent consolidation

Consolidation is an optional candidate-generation stage in the existing repair
study, not a second learner, store, inference runtime, or approval mechanism.
It can follow every training/growth step. Existing behavior selection, final
validation, preparation, publication and rollback remain separate operations.

## Shared numerical primitive

`numerics/refactor.py::refactor_latent_basis` operates on the normalized affine
map `W = E D`, including the encoder's bias row. Thin QR decompositions reduce
the SVD to a core no larger than the latent rank in either dimension. It does
not construct the width-by-width composed map.

The same primitive supports:

- Full-rank algebraic refactoring, preserving the map up to stored FP32 error.
- Numerical-rank merge candidates, with an explicit relative rank tolerance.
- Requested lower-rank prune candidates.
- Empirical input-weighted candidates, using training inputs and replay only.
- A fixed SPD output metric through the existing `metric_apply` primitive.

A zero map remains representable at rank one because the current predictor
format requires a nonempty independent decoder. Zero singular modes use a
scaling floor; that floor changes factor scaling, not the numerical-rank test.
Singular values, numerical rank, operator error of FP32-stored factors and
parameter bytes are reported independently. Operator diagnostics evaluate the
stored factors in FP64; native activation rounding is a separate measurement. A small singular value is not behavioral approval.

Statistical refactoring minimizes empirical weighted output error of the parent
map. Input observations are normalized and augmented with a constant bias
coordinate. This uses their second moment, rather than a centered covariance
that would silently discard the affine component. Full observed rank need not
preserve unobserved directions; the operator-error receipt exposes that fact.

The mathematical fixed-SPD-metric variant does not establish that a measured
sensitivity metric is useful. Automatic functional study integration remains
blocked until a separately validated metric adapter supplies applicable evidence.
The ordinary study configuration accepts algebraic/statistical methods; it
rejects a requested functional method rather than silently using Euclidean loss.
No sensitivity estimation is added to inference.

## Continued learning after a basis change

Historical versions retain the existing encoder-parameter prior by default.
Consolidation studies use a composed-function prior in both control and adaptive
branches:

`loss = sum_i w_i ||error_i - x_i delta_E D||^2 + lambda ||delta_E D||_F^2`.

For fixed full-row-rank `D`, the common latent metric `D D^T` cancels from the
normal equations. The implementation uses least squares to obtain projected
latent targets and the existing ridge solver. It needs no dense composed map.
This preserves the update in output-function space under an invertible latent
basis change, subject to conditioning and FP32 rounding. It is not invariant to
truncation: removing output directions genuinely changes what can be learned.

Prepared consolidated versions record `update_prior: function`. Later ordinary
reference updates and new repair sessions inherit that prior. The decoder and
normalization remain frozen during each individual update. The old append-only
`prepare_validated` contract remains intact; reorganized factors use
`prepare_consolidated` with fresh candidate-bound validation.

## Existing study configuration

Add to the existing `alc-repair-study-config.v1` config:

```json
{
  "consolidation": {
    "ranks": [8, 9, "numerical"],
    "methods": ["algebraic", "statistical"],
    "relative_tolerance": 1e-8
  }
}
```

This example declares candidate ranks, not accepted sizes. Candidate bounds are
eight rank requests, three mathematical methods, and 128 adaptive candidates per
step. Unobservable/excess ranks are recorded as skipped. Original, fixed-update
and grown candidates remain available. No smaller candidate is mandatory.

Each consolidation candidate is measured through the same `EvidenceEvaluator`
and `NativeStreamEvaluator` as existing growth candidates. Identical artifacts
share measurements. Calibration/retention receipts feed the existing Pareto
selector with the job's explicit acceptance policy. Observed endpoint logit
RMSE, maximum absolute logit change and reference-to-candidate KL are available
as mean and `_max` policy metrics when every case has that measurement. Missing
measurements remain missing. These quantities compare against original reference
execution, not automatically against the unconsolidated parent.

A preservation pass now runs through the existing training-diagnostic adapter
**before** Pareto selection. Previously registered successes and observed new
candidate successes form an explicit protected scope. It gates eligibility;
calibration/retention metrics still choose among eligible candidates. Only cases
actually passed by the selected representation become persistent registrations.
The selected observations are reused for correction-retention diagnostics rather
than executing the same checks twice. Later stream batches train the selected
representation using the function prior and retained repair replay. Final
evaluation vetoes the locked result; it never chooses another candidate.

The protection registry is stored inside the existing versioned repair replay,
independently of reservoir sampling. It stores qualified source descriptors and
immutable proof bindings, not a second training database. The host rehydrates
those descriptors through the same proof-admission function and native evaluator
on later jobs. Missing/changed proofs remain in the declared denominator as
unknown. Protected task/family/source inputs cannot enter held-out evaluation.

Optional `preservation` fields in the study config are:

```json
{
  "preservation": {
    "max_lost": 0,
    "max_unknown": 0,
    "min_coverage": 1.0,
    "max_cases": 128
  }
}
```

These are the defaults for consolidation studies and for later studies carrying
a protection registry. Explicit preservation can also be requested for a study
without consolidation. Verified coverage counts known semantic verdicts over
the entire declared protected set; known failures count as losses, not unknowns.
A smaller candidate that violates the configured limits is removed before
Pareto analysis. If no candidate remains eligible, the parent stays active.
An exceeded case/probe budget never silently samples or evicts protected cases.
This scope is declared tested corrections, not all possible model knowledge.

Legacy repair replay without successful-case registrations is explicitly
unresolved. Its rows do not prove that the active model learned them. Such rows
therefore block strict preservation approval until their protected evidence can
be registered; the implementation does not invent successful history. Similarly,
failed rehydration of a newer registration produces an unknown result rather
than removing its case from coverage.

A preservation receipt binds stored representation identity, case/source scope,
limits and observed verdicts. Preparation rechecks its contents and ensures the
next replay retains the parent's registrations. Publication rechecks that
transition against the still-active parent. An ordinary reference update may
still be prepared, but cannot publish over a protected version without a fresh
candidate-bound preservation receipt. Its manifest explicitly records this
validation requirement. No native verification is executed inside numerical
learning or the inference path. Explicit rollback remains available.

## Version and evidence contract

The existing background learning cycle stages accepted consolidation studies
through `ContinualSideband.prepare_consolidated`. It reuses the same immutable
NPZ/JSON version artifacts, replay state, active-parent check, pinned requests,
publication operation and rollback. It does not activate production inference.

The version binds:

- Parent version and parent/candidate representation identities.
- Parent/result rank and parameter bytes.
- Per-step selected method, singular values and measured numerical deviation.
- Fresh calibration/Pareto selection and final validation receipt.
- Acquired-correction retention diagnostics across stream updates.
- The function prior used for subsequent learning.

Representation identity hashes stored names, shapes, dtypes and parameter bytes.
Old versions without that field remain readable; new versions verify it on load.
Normalization is unchanged. Earlier calibration is retained as historical
provenance and explicitly not inherited as certification of a changed candidate.
No publication follows from algebraic equivalence alone. Existing separately
configured automatic publication of validated studies remains unchanged.

## Verification scope

Dense independent numerical controls test full-rank equivalence, optimal
truncation error, empirical/metric-weighted error and continued-update invariance.
Lifecycle fixtures exercise repeated grow/merge, preparation, restart, pinning,
publication, replay, stale-parent rejection, rollback and final-validation veto.
These fixtures are not claims of new language-model knowledge or generalization.
Real-model evidence must separately distinguish cached-activation checks,
endpoint continuation and continuous native replacement over every token.
