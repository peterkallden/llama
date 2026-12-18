# ADR 0020: Separate positive guidance from learned transfer

Status: implemented and actual run complete; see [results](../results/2026-12-18-positive-contract-learning.md).

The user selected positive-only DSL contract learning as the next research direction. The current residual learner reproduces frozen-model transformations; that objective does not independently reward correct DSL output. First test the extracted positive contract material and a bounded causal transfer control.

Reuse existing questions, cached baselines, the shared DSL presentation/parser and native replay seam. Register explanation, demonstrations and their combination before execution. Exclude held-out examples from instructional material. Measure both newly conditioned reference behavior and one-boundary state transfer into ordinary prefixes.

Keep cross-context candidate targets distinct from original-reference residual observations. Do not update the existing learner under false provenance or claim that a prompt effect is learned knowledge. No original weights or production inference are changed.

See the [protocol](../positive-contract-study.md).
