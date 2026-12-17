# ADR 0005: Independent finite-response calibration

Status: accepted research checkpoint; no production activation.

## Evidence

The [locked independent protocol](../independent-calibration-protocol.md) separates discovery, fitting, margin calibration and final evaluation. Native reference execution supplies signed finite response curves along four fitting-derived error directions at five discovery-derived scales. Neither probe axes nor coefficients are selected from the final errors. Every coefficient is frozen before calibration; every margin is frozen before final capture.

The [fresh results](../results/2026-12-17-independent-calibration.md) contain 224 profiles and 9,408 callback evaluations across two quantized models and two layers. Reference replay, identity endpoints and checkpoint restores match exactly. Source, binary, original-model and baseline hashes remain unchanged through the study.

| Scope | Response Spearman | Geometry | Rotated | Independent ranking gate | Upper-bound coverage |
|---|---:|---:|---:|---|---:|
| Qwen3 L0 | 0.7760 | -0.1452 | 0.4883 | Passed | 16/16 |
| Qwen3 L14 | 0.7504 | -0.1023 | 0.4908 | Failed: paired rotated-control interval crosses zero | 15/16 |
| Qwen2.5 L0 | 0.4190 | 0.2302 | 0.5400 | Failed | 14/16 |
| Qwen2.5 L14 | 0.5436 | -0.4560 | -0.0275 | Passed | 16/16 |

All scopes have complete matched-context coverage. The bound criterion targets 90% context coverage and is separate from ordering. A calibrated broad upper bound can pass when directional ranking does not. Actual distributions, point errors, margins and paired intervals are in the result artifacts. These sixteen authored final contexts per scope do not establish population coverage or broad model generality.

## Decision

Allow the next finite-metric condensation research comparison only for Qwen3 L0 and Qwen2.5 L14. Keep Qwen3 L14 and Qwen2.5 L0 negative/inconclusive for this criterion; do not lower or retune it after seeing final results. Lower point-prediction MAE than geometry is not required for ranking research. No universal KL tolerance or inference acceptance policy is implied.

Use the [separately registered condensation final cases](../finite-condensation-protocol.md), the same fitting data for every new learner and identical compact FP32 parameter budgets. Judge actual output KL and propagation against both compact and full references, not the forecast metric alone. Retain all negative learner results. A new error method does not inherit the earlier bound calibrated on archived error methods.

## Limits and remaining work

Finite response is not a converged Jacobian measurement. The four-direction subspace omits interactions and directional structure outside the span. Near-zero interpolation remains an assumption. Earlier precision diagnostics retain their qualified conclusions; this study does not isolate a universal quantization root cause.

The generic C++ numerical module and native model adapter remain separate from fixed tasks and external task scoring. Original weights remain frozen. Shadow validation still computes the original FFN. Online learning, production bypass, teacher/student transfer, independent latent models, richer contexts/backends and long-horizon behavior remain separate checkpoints.
