# Quantized execution requires sensitivity scale validation

Status: observed measurement limitation and next research boundary, 2026-12-16. This records findings, not a production policy or a negative conclusion about functional condensation.

## Registered result

The two-radius GPU measurement failed the preregistered local stability gate on both models. Calibration mean relative Fisher Gram differences were 0.870099 for Qwen3 and 0.888299 for Qwen2.5, against a 0.25 threshold. Selected final KL-prediction errors were worse than the geometric control: 7.82552 versus 1.21772 on Qwen3, and 1.82523 versus 1.05256 on Qwen2.5. These are relative absolute prediction errors, not KL values or answer accuracies. Selection used calibration only, and the original source/binary/settings remained fixed for all registered waves.

This is a failed estimator at the tested radii. It is not evidence that a functional latent representation cannot exist. The train-only rank-3 PCA span also covers only 28.98% / 31.35% of training residual energy; local numerical reliability and approximation-error coverage are separate limitations.

On final contexts, mean geometric error-energy coverage is 6.50% / 5.81% for Qwen3 ridge/latent errors and 2.69% / 2.44% for Qwen2.5. This quantifies a narrow probe span, not the fraction of functional information preserved. Numerical stabilization alone would not demonstrate full-error coverage.

## Diagnosis and evidence strength

1. The reference/identity controls and observer-disabled comparison match exactly. Actual input Gram errors on Qwen3 are around 1e-5, far smaller than output-metric instability. The intended directions were applied accurately enough that simple dose mismatch does not explain the large change.
2. The CUDA quantized vector path explicitly calls `quantize_row_q8_1_cuda` on floating activations before multiplication (`ggml/src/ggml-cuda/mmvq.cu`, quantized matvec path). `ggml/src/ggml-cuda/quantize.cu::quantize_q8_1` uses block maxima, integer rounding and FP16 scales. Frozen stored weights do not make this execution map smoothly varying at arbitrary perturbation scales.
3. A post-hoc CPU component experiment held the dequantized Qwen3 query weights fixed and evaluated the first downstream RMSNorm/query projection on the first calibration context. Floating activations gave relative two-radius Gram difference 0.000003904; Q8_1-style activation rounding and FP16 scale gave 0.515729. This is a controlled replica demonstrating a mechanism, not a native full-model GPU ablation.
4. A separate native full-model CPU control held backend, eight threads, context, prompt and basis fixed. All 310 dequantized tensors were compared and matched exactly between the original Q8 file and its F32 conversion. Relative two-radius Fisher Gram difference was 0.826303 for Q8 and 0.157839 for floating weight storage. Both use their own reference execution; identity checks match exactly. The same decoded weights can therefore show substantially different local sensitivity stability under different numerical execution paths.

The full-model control changes tensor format and native arithmetic kernels together and uses one calibration context. It does not isolate a single quantizer or establish generality. Default floating KV-cache precision remains; this is not an all-operations-exact-FP32 control. The component ablation establishes that activation quantization can cause the effect, while the native control corroborates an important numerical contribution to the full-model failure. Nonlinearity, residual-span coverage and other precision effects remain possible contributors.

These are post-hoc diagnostics, labeled separately from the registered held-out evaluation. They do not change the original failed gates or select a successful radius retrospectively. They also do not establish that the same cause explains historical FlyDelta results, whose evidence and probe conditions differ.

## Next checkpoint

Validate an empirical finite-scale sensitivity measurement on the original quantized execution before training a weighted learner. Use discovery/calibration data to investigate perturbation scales relative to numerical resolution, retaining multiple radii, random/geometric controls and an explicitly labeled floating diagnostic. Preserve the reference model and do not silently substitute floating execution as the production target.

Predeclare any revised estimator and scale selection before a new untouched final evaluation. Distinguish a finite-scale response model from a converged Jacobian/Fisher estimate. Test both independent perturbations and actual approximation errors, including out-of-span effects. Keep numerical primitives task-independent. No weighted condensation, additional learner capacity or production activation follows from the present results.

Run evidence is in [the sensitivity results](../results/2026-12-16-sensitivity.md). The source model is unchanged; the diagnostic F32 copy and scripts are retained in the workspace, outside production model configuration.
