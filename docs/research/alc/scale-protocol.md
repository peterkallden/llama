# Scale-aware functional sensitivity

This continues [decision 0003](decisions/0003-quantized-sensitivity-scale.md). It validates a measurement primitive before sensitivity-weighted condensation. Model weights remain frozen, the original GGUF files are unchanged, and no experimental approximation is activated in production.

## Numerical contract

`sensitivity.py::rms_perturbation` computes `delta = alpha * RMS(x) * v / RMS(v)`, equivalently `alpha * ||x|| * v / ||v||` for equal-width vectors. It is independent of task identities and labels. Probe generation converts submitted states to float32 and uses the actual plus/minus half-displacement norm for difference denominators. Actual input Gram matrices and centering errors remain recorded.

The opt-in native difference export reports central, forward and backward directional changes at the same reference distribution. It exports exact raw and probability-weighted Gram products, including cross-products between neighboring scales. Thus directional cosine agreement is computed from full-vocabulary inner products, not a random sketch. Each native wave respects the existing twelve-arm/five-pair limits.

Central raw sensitivity energy is the squared logit-change norm per squared displacement. Fisher-weighted energy removes common logit shifts. Finite distribution response is `(KL(reference, plus) + KL(reference, minus)) / ||delta||^2`; it is not called a converged Jacobian. One-sided logit/Fisher energies and forward/backward cosine are separate diagnostics. A near-zero vector has undefined directional cosine, recorded as missing rather than zero agreement. Absolute energy differences and floors accompany relative variation.

## Reference and checkpoint conditions

The optional `state_seq` prefix path uses existing sequence-state serialization, bounded to 64 MiB, rather than a new cache or store. The unmodified full-prefix run remains the baseline. Its last-token rewind is checked; a serialized-prefix restore then re-decodes that token and must match the baseline before candidate evaluation. Every arm clears memory and restores the same immutable prefix snapshot. Each identity intervention is checked through the requested continuation horizon. Requested and actual cache types, actual layer devices and effective GPU layer counts are exported. Paired-wave analysis rejects changed placement or non-identical reference receipts.

Before registration, compare full prefix rebuilding and serialized replay on two existing contexts, five arms and three forced continuation tokens. Require all numeric records, including central/one-sided metrics, to be identical. This is a research-harness optimization, not a production checkpoint policy.

## Data, directions and conditions

Archived Phase 1b training data fits full residual ridge and a rank-32 fixed-teacher/decoder ridge sideband at layers 0 and 14. Both use penalty 0.01 and training-only normalization. No new representation or objective is trained. Old sensitivity fixtures are explicitly retired into four discovery and four calibration contexts. Eight new underlying tasks form the final set, two per authored family (arithmetic, exact copying, simple Python expression and list maximum). Final labels are balanced overall and within family. This remains a small authored task-family test, not broad agent-domain evaluation.

For each context/layer, the deployed quantized reference defines a unit direction from its actual full-ridge residual approximation error and one orthogonal seed-113 random direction. These numeric axes are shared across paired format/backend/KV conditions. The second actual approximation is the fixed compact residual candidate; report both its projection coverage and its prediction error. Testing a probe aligned with the first actual error is explicitly conditional on that direction and uses expensive reference observations. It is not an amortized inference predictor or evidence of independent cross-model transfer.

Five scales are fixed by `logspace(-4, -1, 5)`. Four overlapping adjacent-scale waves each contain four +/- direction pairs and identity. The first wave additionally measures the two actual approximation arms. Shared scales between waves must reproduce the same numeric metric. This also supplies a check against changed KV state or execution conditions.

Primary conditions are Qwen3 0.6B Q8_0 and Qwen2.5 1.5B Q4_K_M on GPU with automatic fitting, both layers, all discovery/calibration contexts and new final contexts. Development uses horizon zero; final runs also measure three reference-forced continuation steps, with prediction gates restricted to step zero. Numerical diagnostic conditions use three independent retired discovery contexts at the middle layer: Qwen3 Q8/F32 storage on CPU, each with F16/F32 K and V cache. The existing exact comparison of all 310 decoded Qwen3 tensors is bound by model hashes. These diagnostics do not enter primary scale selection or final efficacy claims.

Native format changes also select different arithmetic kernels; they do not isolate activation quantization or accumulation precision individually. A separately labeled component experiment can hold decoded query weights and normalization inputs fixed while toggling Q8_1-style activation rounding and float32/float64 accumulation on multiple discovery contexts/layers. It is a CPU replica, not a native GPU kernel ablation. The actual native CPU/GPU and KV contrasts remain separately visible.

## Stable intervals and selection

Discovery sets a per-direction absolute energy floor `max(1e-12, median discovery Fisher energy * 1e-6)`. A stable interval needs at least two consecutive scales, adjacent Fisher directional cosine >= 0.9, and total max-minus-min energy no greater than the floor plus 0.35 times the maximum energy for each direction. Both central Fisher energy and finite KL energy must pass. Check the entire interval, not merely a chain of small neighboring changes. An absolute-small null direction may be magnitude-stable, but its cosine remains reported as undefined.

Only stable intervals may yield median aggregate predictions. Raw-energy medians additionally require raw-energy/cosine stability; a functional interval does not silently authorize aggregation of unstable raw logits. Single finite scales are evaluated as an explicitly separate family, with no robust-aggregation claim.

Compare central Fisher quadratic prediction with finite-KL diagonal prediction. For either, a nonnegative out-of-span coefficient is fitted using only calibration actual errors. The geometric control and randomized-orientation control use the same calibration partition and a nonnegative L1 fit, matching the primary absolute-error objective. A robust interval must cover at least 75% of calibration contexts. Choose by calibration MAE, then wider interval, lower scale index and method name. No final output selects the scale, interval, coefficient, task, direction or method.

On final contexts, apply the selected interval and its fixed eligibility rule. Report abstentions and all-context coverage; do not silently drop unstable contexts. The descriptive prediction gate requires >=75% final coverage, lower MAE than geometry and the orientation control on matching cases, and rank correlation no lower than geometry. Undefined ranks cannot pass. Record actual absolute errors, RMSE, symmetric relative error with a floor, projection energy, per-arm outcomes and scenario-level uncertainty. With eight authored final contexts these gates are preliminary evidence, not production acceptance or robust population guarantees.

## Reporting and stopping

Report complete matrices/curves, stable intervals, central/one-sided agreement, raw and Fisher cosine, scale-to-scale ranking, absolute and relative variation, actual KL/logit effects, continuation propagation, layer/model/backend/KV differences and cost. Preserve all unsuccessful scales. Count reference, checkpoint and identity checks. Storage/kernel/accumulation effects not independently isolated must remain qualified.

If finite-scale predictions fail held-out controls, retain unweighted residual regression as the reference and document the failure. If a single finite scale succeeds while infinitesimal estimates do not, investigate finite-scale response as a research candidate without calling it a derivative. No weighted condensation, additional learner capacity, knowledge promotion or production activation follows automatically from this study.

## Practical-amplitude extension

The first registered round remains intact. Its five scales end at alpha 0.1. The separately specified signed-response interpolation abstained on many first-round final contexts because actual residual errors exceed that measured amplitude. This is a measurement-coverage failure; rankings or fitted quadratic predictions beyond the measured response range do not resolve it.

A second exploratory round uses the same training fits, development partition, directions, selection criteria, methods and controls. Its grid was fixed from development error norms alone, before new final capture: lower = min(0.01, half the minimum development error/state norm ratio), upper = max(0.5, 1.5 times the maximum development ratio). The observed development maximum is 0.3178623748. Five logarithmic scales are [0.01, 0.02659147948, 0.07071067812, 0.18803015465, 0.5]. The numerical API receives an explicit registered grid; it does not encode these task or experiment choices in a generic primitive.

Eight additional untouched tasks replace the first-round final set. First-round final tasks are retired and do not confirm this extension. Selection and signed-response calibration are locked before any new final capture. The CPU/storage/KV diagnostic matrix is reused as first-round evidence; it does not select the extended primary grid. This follow-up responds to a gap found in the initial study and is reported separately, including failures and coverage.

The secondary response method interpolates signed KL along each measured axis in squared displacement, anchored at exact zero and with no extrapolation beyond measured amplitudes. Both original and rotated responses for both error arms must be covered to include a context. It sums the two axial contributions and fits a nonnegative out-of-span coefficient on calibration only. This additive approximation ignores cross-direction interactions. It remains conditional on full reference queries, not a cheap inference-time estimator. Its class, controls and fitting objective were fixed before this follow-up's final capture.

Cross-format controls share prompt/token identities and canonical axes, but recompute their own reference states. Exact checkpoint equality is required within a +/- pair and across repeated waves of one numerical condition, not between different arithmetic formats. The fixed-input component control is distinct from this full-model comparison.
