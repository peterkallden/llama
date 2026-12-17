# ADR 0017: Warm residual learning before preference objectives

Status: implemented and first execution complete; see [results](../results/2026-12-17-imported-residual-training.md).

Continue the existing shared sideband using original-model FFN reference pairs collected from imported full contexts. Reuse the current learner, replay and versioned persistence. Keep positive-only/contrastive interpretation deferred: those source vectors describe different contexts and cannot be relabeled as same-operation residual targets.

The experiment owns explicit source-family partitions and chat input preparation; generic numerical primitives remain independent of tasks and answers. The original model and historical learner store remain unchanged. One active learner is used across namespaces. Fixed capacity makes this a learning integration slice, not a growth study.

See the [training contract](../imported-residual-training.md). Geometric prediction and downstream behavior require separate evidence; successful publication of versions alone does not establish improved answers or independent execution.
