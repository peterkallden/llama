# Reference sensitivity validation results

These are completed bounded experiments for decision 0002. Generic numerical code remains independent of task identities and expected answers. No weighted condensation learner or production integration was added.

The research branch was fast-forwarded from 893152b169 to feature/llama-agent at 2a86e38095 during implementation. All 33 then-existing local ALC files were verified byte-for-byte preserved. The new native probe and adapter test were built against the updated base. The experiment was registered after that build.

| Model | Selected radius | Method | Calibration radius difference | Final prediction error | Geometric control | Rotated control | Exploratory gate |
|---|---|---|---|---|---|---|---|
| qwen3 | 0.001 | fisher_with_floor | 0.870099 | 7.82552 | 1.21772 | 9.96975 | False |
| qwen25 | 0.001 | fisher_with_floor | 0.888299 | 1.82523 | 1.05256 | 1.753 | False |

## Interpretation

Prediction error is scenario-macro relative absolute KL-prediction error, with a calibration-only denominator floor. Lower is better. The selected model, radius and complement scales use only four calibration contexts. Four final contexts cover arithmetic, copying, a Python expression and maximum-of-list selection. These authored fixtures are too small for a general capability or transfer claim. Complete per-context, per-arm, two-radius and continuation results are preserved in the exported JSON. Scenario bootstrap intervals are descriptive.

The registered locality gate failed on both models. See [decision 0003](../decisions/0003-quantized-sensitivity-scale.md) for the numerical diagnosis and its limits: a fixed-weight component replica shows activation rounding can cause the effect, and a one-context native CPU control reduced radius difference from 0.826303 (Q8) to 0.157839 (floating weight storage), with all 310 decoded tensors exactly equal. The native control changes arithmetic kernels as well as storage format, retains default floating KV precision, and is post-hoc rather than new efficacy evidence.

The metric is rebuilt using reference probes for each context. Its validity is restricted to the three probed training-PCA directions; an isotropic complement and geometric/random-orientation controls expose coverage limitations. Inspect mixture, outside, ridge and latent errors separately: a good within-span quadratic estimate does not establish accuracy on full approximation errors. No conclusions about absence of functional information follow from a restricted-span failure.

Each model completed two eleven-arm waves: 704 arm/continuation endpoints, 64 sensitivity-metric endpoints, 16 rewind checks and 64 identity endpoints. Disabled/observed capture logits, all identity endpoints and all rewind comparisons have zero maximum logit difference. The observer binary is used only for reference capture; the functional binary was extended opt-in.

Build and focused verification passed: the two ALC CTests (18 Python cases plus C++ contracts), test-tool-adapters from the merged feature changes and scoped ty. Peak process RSS is available in the external time logs where recorded; analytical endpoint/derivative buffer accounting is labeled separately from actual memory measurements. Native elapsed times include prefix rebuilding and full FFN evaluation. No net speedup or amortized inference efficiency is demonstrated.

Next actions must follow the observed estimator coverage and final controls. The exploratory gate is descriptive and cannot alone justify production activation or a general JEPA advantage. Preserve this negative-result path before increasing learner complexity.
