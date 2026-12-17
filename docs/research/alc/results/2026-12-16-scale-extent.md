# Practical-amplitude sensitivity follow-up

This is the separate practical-amplitude follow-up in [the scale protocol](../scale-protocol.md). The [initial study](2026-12-16-scale.md) remains unchanged. Its final cases were retired; eight new final tasks evaluate the extended grid. No weighted learner or production activation was added.

| Condition / layer | Selected alpha interval | Method | Coverage | Prediction MAE | Geometry MAE | Rotated MAE | Descriptive gate |
|---|---|---|---|---|---|---|---|
| q3-gpu-L0 | 0.07071068 - 0.07071068 | central_fisher | 100.0% | 0.006115389 | 0.009383847 | 0.006308871 | True |
| q3-gpu-L14 | 0.07071068 - 0.07071068 | central_fisher | 100.0% | 0.006796444 | 0.01587902 | 0.00801109 | True |
| q25-gpu-L0 | 0.07071068 - 0.07071068 | finite_kl | 100.0% | 0.00498495 | 0.003509883 | 0.004748239 | False |
| q25-gpu-L14 | 0.5 - 0.5 | finite_kl | 100.0% | 0.01779936 | 0.0313464 | 0.01637588 | False |

## Interpretation and boundaries

Primary methods and parameters were selected on the four retired calibration contexts and locked before any new final capture. Absolute error is primary; RMSE, symmetric relative error, per-arm error, rank correlation and paired scenario-bootstrap intervals remain in the full JSON. Eight authored final contexts do not establish broad task or backend generality. Single-scale selections are finite response estimates, not robust medians or converged derivatives. Every scale is preserved.

The separately registered response-curve analysis was specified before final capture and its calibration hash was frozen before final sweep results. It interpolates signed KL responses at actual error amplitudes, with no extrapolation outside the measured range. Its additive-direction assumption and reference-query cost differ from a learned compact predictor. It is secondary evidence and does not replace the primary outcome. See its coverage, abstentions and matched geometric/orientation controls in the exported report.

Directions are a canonical deployed ridge-error axis and an orthogonal seeded random axis. The seed derivation shares a base draw for scenario names with the same prefix; separate orthogonalization changes the resulting direction across contexts/layers, but these are not independent random base draws. This limits generality over random directions. Primary results also condition on reference observations of the supplied error direction.

Paired numerical controls cover three retired discovery contexts: Qwen3 Q8/F32 CPU storage and F16/F32 KV precision at the middle layer. All 310 decoded Qwen3 tensors were previously verified exactly equal and their hashes bind the floating copy. Native dtype changes also select associated kernels; the full-model contrasts do not independently isolate activation rounding, accumulation and kernel selection. The component factorial uses fixed decoded query weights and normalization inputs on three contexts/two layers, toggling Q8_1-style activation rounding and float32/float64 NumPy GEMV dtype. It is not a native full-model GPU ablation.

Actual layer devices, effective offload counts and KV types match capture and probe conditions. Reference, identity and checkpoint receipts are retained; all checked logits match exactly. Duplicate scales must reproduce across overlapping waves. The state-sequence checkpoint path was compared with full rebuild on two contexts/five arms/three forced tokens and all numeric records were identical. The unmodified reference remains the control.

Development and CPU diagnostics use horizon zero; final deployed runs preserve three reference-forced continuation steps. Their raw logit/KL effects are retained, but primary predictive gates are at step zero. Measurements include full FFN evaluation, capture, checkpoint copies and repeated model calls. No net speedup, free-running capability, online learning or knowledge-transfer claim follows.

Build, both ALC CTests (C++ contracts and 21 initial Python cases), followed by all 22 Python cases after grid parameterization, scoped ty and source formatting passed. Registered source hashes and binary hashes match the executed waves. The latest scoped ALC CTests include all 22 Python cases. Sources and provenance are exported with the alc-scale-extent prefix. The reused CPU KV contrast is qualified by the explicit Flash Attention F32-to-F16 casts recorded in the numerical summary.


## Native KV precision diagnostic

The post-hoc native CPU control disables Flash Attention, keeps identical decoded F32 weights, and compares F16/F32 KV on the same three retired discovery contexts at the two smallest original scales (alpha 0.0001 and 0.0005623413). Across the six context/direction pairs, median symmetric Fisher-energy variation falls from 0.595892 with F16 KV to 0.00534867 with F32 KV; median directional cosine rises from 0.669954 to 0.999975. F32 variation ranges from 0.000690 to 0.012142 and cosine from 0.999907 to 0.999993. Exact reference/checkpoint/identity checks pass. This establishes a precision-mode effect in the controlled native CPU path, including any associated dtype-dependent attention kernels; it does not isolate a single accumulator or establish generality across deployed quantized backends. References are recomputed within each mode. Together with the activation-rounding replica, it shows that more than one numerical mechanism can matter.
