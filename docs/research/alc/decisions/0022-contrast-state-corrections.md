# ADR 0022: Learn paired state differences without relabeling controls as failures

Status: implemented and registered native diagnostic complete; see [results](../results/2026-12-20-contrast-state-learning.md).

The previous absolute positive-state learner reduced geometric error without
preserving the known syntax correction. Its two training controls were already
valid, so there is no verified negative training set in that capture. Do not
convert the consumed held-out failure into a training example or invent repair
certification.

Add a typed cross-context difference objective anchored to the frozen parent
prediction. Reuse the updater, replay, source-bound candidate registration and
native evaluation. Keep fixed capacity and run all three declared conditions.
Report real responses and geometric training metrics separately. This isolates a
training-objective comparison without claiming that the reason for the earlier
negative result has been established.

See [the objective and boundaries](../contrast-state-learning.md).

The observed candidates are nearly identical to absolute-state candidates: the
parent error is almost orthogonal to the fixed decoder. All twelve generated
candidate responses match the previous method token for token. Preserve the
negative outcome and use genuine repair/preference data with a functionally
different objective or adaptive representation for the next study.
