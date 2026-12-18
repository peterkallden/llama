# ADR 0018: Match the new reference execution before comparing downstream behavior

Status: implemented and actual run complete; see [results](../results/2026-12-18-imported-downstream.md).

Reuse the existing functional replay session and residual-patch seam. Extend their opt-in input contract for structured full chat contexts and matching prefix batch size. Do not remove tool schemas, truncate contexts, reinterpret imported cross-context vectors as residuals, or silently compare captures made under different numerical execution conditions.

Evaluate the frozen prior and final checkpoint at equal size. Separate reference-forced KL propagation from independently generated greedy responses. Both experiments apply one final-prompt boundary replacement, followed by the unmodified model. Neither establishes continuous sideband operation, a standalone model, host tool correctness or an execution speedup.

Exact cached-original, checkpoint, identity-trajectory and identity-response checks are prerequisites. Existing raw-text probe defaults remain available. No objective, learning parameter, acceptance threshold or training source is changed by this comparison.

See the [protocol](../imported-downstream.md).
