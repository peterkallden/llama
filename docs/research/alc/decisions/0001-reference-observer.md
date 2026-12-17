# ADR 0001: independent bounded reference observer

Status: accepted for the initial experimental PoC; active inference modification remains out of scope.

ALC needs mathematical within-operation observations rather than the behavior-pair deltas and promotion lifecycle owned by FlyDelta. Existing evaluation callbacks expose the needed dense-Qwen boundaries without a core graph API change. Existing recirculation helpers provide useful future replay seams but impose exclusive context and memory assumptions.

Use a separate opt-in PoC, the shared model loader and backend-neutral tensor getter, plus offline NumPy analysis. Restrict capture to three layers, one token and one sequence per call, and 64 tokens per scenario. Preserve reference inference and reject unsupported boundaries. Persist experimental JSONL and sideband JSON, with provenance supplied by the runner. Do not introduce a custom GGUF architecture or production store.

Initially freeze a whitened PCA target encoder. This makes the dynamics objective inspectable and prevents the target from shrinking to zero during optimization. Measure student rank and prediction error; it does not guarantee a noncollapsed student. Compare random projection, PCA regression, direct regression and an objective-matched bottleneck before investing in EMA or SIGReg. These are candidate strategies, not assumed improvements.

Consequences: early experiments are reproducible and independent of FlyDelta. CPU/GPU readback and JSON serialization make capture expensive. The finite target rank and limited scenarios constrain latent dimensions. Raw residual accuracy is only a diagnostic; functional relevance, useful execution savings, persistent online condensation and cross-model transfer still require separate evidence.
