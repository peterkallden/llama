# ADR 0021: Keep positive state learning distinct from original residual regression

Status: implemented and first controlled run complete; see [results](../results/2026-12-18-positive-contract-learning.md).

Positive demonstrations corrected the known held-out failure in the reference context, and their full observed state carried the correction into the ordinary prefix. Fit a small, warm state-target pilot with unchanged capacity and historical replay, rather than silently passing cross-context outputs to the original-reference observation API.

Reuse the existing numerical update, parameter formats and replay sampler. Admit targets using training-source evidence only. Fit all three eligible conditions once, with the existing penalty and identical replay. Keep immutable experiment versions separate from the current v19 store and any production activation.

The loss is explicitly state-space MSE, not a positive-token or direct behavioral loss. Its first equal-byte candidates reduce state target error but do not correct the held-out syntax failure. Preserve this negative result. Next locate the loss of functional effect between exact transferred state, representation/decoder constraints and learned prediction; do not infer a specific cause from MSE alone or declare positive-only learning impossible.

See the [learning contract](../positive-state-learning.md).
