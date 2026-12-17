# 0004 - Separate numerical stability, amplitude coverage and predictive validity

Status: measurement research completed; weighted condensation and production activation remain gated.

## Evidence and distinctions

- Repeated identical scales and restored states reproduce the same metrics. The observed instability is variation with perturbation scale, not run-to-run randomness or an observed checkpoint/KV drift.

- Multi-context CPU controls confirm that storing identical decoded Qwen3 coefficients in F32 substantially reduces small-scale sensitivity instability. Native tensor format also selects arithmetic kernels, so this is not a one-factor causal ablation of the complete model.
- A query-projection replica fixes decoded weights and normalized inputs while toggling Q8_1-style activation rounding and float32/float64 GEMV dtype. Rounding causes strong small-scale energy and directional variation; float64 projection does not remove it. This establishes that mechanism in the controlled component, not its exclusive contribution to the whole deployed model.
- F16/F32 KV storage produced identical curves in the tested CPU path. Checkpoint sizes verify changed storage. A verbose execution trace confirms Flash Attention; the existing graph converts F32 K/V to F16 before attention. This contrast does not isolate higher-precision attention arithmetic and cannot exclude KV-related effects in other kernels.
- Across formats, each reference is recomputed under its own arithmetic. Middle-layer reference states differ by 2.63-4.30% in relative norm across the three CPU contexts. Exact checkpoint equality applies within a paired +/- experiment, not across different arithmetic formats. The component replica fixes the numerical input explicitly.
- A stable floating execution is a different numerical function from the deployed quantized execution. Stability of the former does not by itself establish prediction of the latter's approximation errors.
- The first grid ends at alpha 0.1, while many actual errors are 0.11-0.32 of state RMS. Signed-response interpolation therefore abstains on 75-100% of first-round final contexts. Better matched-subset errors or quadratic predictions beyond measured amplitudes do not fix that coverage failure.
- The practical-amplitude follow-up preserves the first round and uses a development-derived 0.01-0.5 grid and eight additional untouched final cases. All method selection and response calibration are frozen before new final capture. No final case is used to tune its method.
- Single-scale Fisher or finite-KL measurements are finite response estimates, not converged infinitesimal derivatives. Median aggregation is allowed only on validated contiguous intervals; a chain of individually small changes does not establish a stable whole interval.
- Accurate directional ordering, accurate absolute KL prediction and adequate coverage are different requirements. Retain all three and the randomized-orientation and geometric controls. A lower calibration vector error or a better final rank alone is insufficient.
- The supplied full-ridge error axis uses reference observations of that error. Success there is conditional reference-query evidence. The compact error's out-of-span component and separate outcomes must remain visible; neither two-axis probing nor additive interpolation establishes a general state-space metric.

## Native KV precision follow-up

The post-hoc native CPU control disables Flash Attention, keeps identical decoded F32 weights, and compares F16/F32 KV on the same three retired discovery contexts at the two smallest original scales (alpha 0.0001 and 0.0005623413). Across the six context/direction pairs, median symmetric Fisher-energy variation falls from 0.595892 with F16 KV to 0.00534867 with F32 KV; median directional cosine rises from 0.669954 to 0.999975. F32 variation ranges from 0.000690 to 0.012142 and cosine from 0.999907 to 0.999993. Exact reference/checkpoint/identity checks pass. This establishes a precision-mode effect in the controlled native CPU path, including any associated dtype-dependent attention kernels; it does not isolate a single accumulator or establish generality across deployed quantized backends. References are recomputed within each mode. Together with the activation-rounding replica, it shows that more than one numerical mechanism can matter.

The diagnostic adapter originally omitted a report-envelope field supplied by the normal runner. The repair reuses the completed, unchanged native F16 results and verifies the regenerated probe hash. Original and repair sources, the failure log and the repair receipt are retained. The numerical method and primary selections are unchanged.

## Outcome

The initial primary study and the fresh practical-amplitude follow-up both pass the descriptive prediction gate at the two Qwen3 layers and fail it at both Qwen2.5 layers. All selected methods use a single finite scale, not robust aggregation. In the follow-up, all four scenario-bootstrap intervals for prediction-MAE differences against rotated directions cross zero. The small authored sample does not establish a general measurement primitive.

The secondary signed-response interpolation now covers all eight fresh contexts in all four model/layer groups; initial coverage was only 0-25%. It has lower MAE than geometry and rotated directions in three groups. At Qwen2.5 layer 0, geometry still has lower absolute prediction error (0.00350988 versus 0.00401044 nats), while response interpolation has much better ordering (Spearman 0.8853 versus -0.5294). Its rank correlations exceed both controls in all four groups. This makes finite response a candidate for further ranking validation, not a validated general sensitivity metric: the supplied ridge-error direction, small task-family sample and additive-axis approximation remain restrictions.

See the [initial scale study](../results/2026-12-16-scale.md), [practical-amplitude follow-up](../results/2026-12-16-scale-extent.md) and [protocol](../scale-protocol.md). No failed scale, abstention, control or original final set was discarded.

## Boundary and next experiment

Failure of these bounded estimators does not refute the research hypothesis that geometric and functional significance differ. Probe-span coverage, nonlinear interactions, calibration and reference-query dependence remain explicit limits.

Keep full, unweighted residual regression as the reference. Do not train sensitivity-weighted condensation or activate an approximation in production based on this study. Model files, original execution and deterministic disabled behavior remain unchanged.

A subsequent measurement study should freeze independent probe directions, calibration and genuinely new contexts before evaluation; predict errors not supplied as the probe axis; cover the error amplitude distribution and report abstentions. If finite response remains the promising candidate, test nonlinear/additive-direction approximation error and absolute calibration separately from ranking. The completed Flash-Attention-disabled CPU control isolates a useful KV precision-mode effect, but cannot substitute for held-out predictive validity. Further native activation/kernel/accumulation separation still requires a separately controlled setup.

Preserve the current research implementation in `pocs/agent/alc` and task-independent primitives in `sensitivity.py` / `functional-metrics.h`. Fixed fixtures, labels, scale selection and acceptance rules stay in the experimental driver. No task routing, runtime store or learning policy is added to the daemon.
