# Cross-context contrast correction learning

This research objective reuses the existing fixed-representation proximal updater,
original-reference replay, immutable experiment candidates and native downstream
comparison. It does not update model weights, change the continual store or
activate production inference.

## Objective and provenance

For each training-only paired capture, let `x` be the ordinary input, `b` the
ordinary reference after-state and `t` the positive-conditioned after-state.
With frozen parent residual predictor `f0`, define the desired correction

    d = t - b
    target_after = x + f0(x) + d

Fit the existing predictor to this derived target plus original-reference replay
and the existing proximal parameter penalty. The implied positive loss is

    ||(f(x) - f0(x)) - d||^2

This differs from absolute positive-state regression: the parent approximation
error is not included in the requested change. Decoder, normalization, rank and
parameter byte budget stay fixed. Gain defaults to one; the numerical wrapper
supports an explicit positive finite gain but the registered study does not tune it.

The adapter preserves the actual captured vectors and hashes as
`cross_context_state_contrast`; derived fitting targets are temporary numerical
arrays, not falsely certified original FFN observations. It verifies capture
values, training partitions and positive behavior using the existing driver.
Original-reference replay keeps its separate admission contract.

## Relation to FlyDelta

FlyDelta has contrast-repair synthesis and robust direction estimators. This
slice transfers the paired-difference idea; it does not call FlyDelta's direction
builder, use its normalized direction geometry, copy its promotion policy or
claim equivalence to its full verified repair flow. Contexts are not partitioned
into separate namespace memories.

Both available training controls already produce valid calls. They are controls,
not verified negatives. The experiment therefore tests conditioned-state
contrasts, not demonstrated repair learning. The historically failing evaluation
case remains outside training. No preference/ranking, token likelihood, DPO or
functional loss is implemented by this state-space objective.

## Execution

Use `positive_state_learning.py register STUDY OUTPUT --objective contrast_delta`
and then `positive_state_learning.py run OUTPUT`. Omitting the objective retains
absolute positive-state regression and old registered protocols retain that
behavior. The registration binds sources, parent, captures, replay, model,
binaries and presentation. All three conditions are fitted and locked before
native evaluation, without held-out selection. Native execution checks reference,
identity and cached frozen-v19 controls and scores parser plus requested fields.

The current four historical cases are a diagnostic comparison, not independent
new-family generalization. Broader verified repair pairs, untouched task-family
retention tests, functional output objectives and adaptive capacity remain open.
