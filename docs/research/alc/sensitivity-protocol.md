# Reference distribution sensitivity validation

This implements the measurement checkpoint in [decision 0002](decisions/0002-validate-functional-sensitivity.md), not weighted condensation or production integration.

## Numerical and experimental responsibilities

`functional-metrics.h::distribution_gram` computes a small logit Gram matrix or reference-distribution covariance Gram matrix from supplied directional logit derivatives. It does not read task identities or expected answers. `sensitivity.py` owns generic projection, nonnegative scale calibration and metric-prediction error. The adapter owns model/layout compatibility, actual patch vectors and isolated reference execution. `sensitivity_study.py` owns fixed tasks, partitions, rank, seeds, arms, selection and scoring. No semantic routing is added to model execution.

The source model weights remain frozen. The ordinary inference path is unchanged. The existing functional executable retains its old behavior unless the manifest explicitly requests `export_sensitivity_metric`. Existing arm, context and sequence limits remain. Probe pair count is bounded to five, so experiments must use bounded waves.

## Inputs and preregistration

Use the archived Phase 1b training observations and previously selected residual sideband separately for each model. Train-only normalization, a full residual ridge fit with penalty 0.01 and the top three residual PCA directions are fixed before new captures. Report training sample/scenario counts, input numerical rank/condition number, residual effective/numerical rank, retained energy and basis orthogonality. These ranks describe sampled vectors, not learning eligibility or proof of task diversity.

Archived discovery material informed the integration analysis; archived training supplies the fixed basis and predictors. Eight new authored contexts cover arithmetic, exact copying, a simple Python expression and maximum-of-list selection. Four `validation` rows have the explicit role `calibration`; four `evaluation` rows are final. There is one context from each family in each partition, with distinct underlying task identities and balanced A/B labels. This is a very small cross-context diagnostic, not broad agent-domain generalization. Arithmetic operands are outside all earlier ALC evaluation ranges. No expected answer enters the metric or predictor.

`register` writes cases, model/fit fingerprints, native binary hash, source snapshot, radii, seeds, methods, controls, selection rule and exploratory gates before reference capture. Both relative radii (0.001 and 0.0005 times max(1, reference state norm)) are evaluated. Selection uses only the new calibration contexts, never final outcomes.

## Bounded model waves

Each radius has eleven arms: identity; plus/minus for each of three basis directions; an independently drawn within-span mixture; an orthogonal random direction; the full residual ridge candidate; and the archived calibration-selected residual latent candidate. No case is selected based on disagreement or outcome. A wave has eight scenarios, 352 arm/continuation endpoints, eight rewind checks, 24 matched sensitivity pairs and 32 metric records. Each model has two serial waves.

Each arm rebuilds the exact reference prefix. The patch applies after the original middle-layer FFN, through the existing layer-input replacement API. The original FFN is still computed. The probe checks patch application and the captured source state, requires reference/identity replay agreement, and follows three reference-greedy forced tokens. This measures bounded KV/logit propagation, not free-running capability.

For each coordinate pair, check actual float32 patch displacement and centering. Asymmetry above 0.001 of half-displacement is refused. Retain the actual input Gram matrix to quantify deviation from the intended orthonormal basis. For every endpoint, central differences give directional logit columns D. Compute `K_logit = D^T D` and `K_fisher = D^T (diag(p)-p p^T) D`, with p from full-vocabulary reference logits at that endpoint. Stable softmax moments avoid a vocabulary-sized Fisher matrix. These are local coefficient-space metrics; they do not estimate sensitivity outside the probed span. Constant logit shifts are null directions of the distribution metric, but not of the logit metric.

The first derivative of KL at the reference is zero. This protocol estimates logit derivatives and then forms the probability-weighted quadratic metric, rather than misusing the central first difference of scalar KL.

## Calibration and held-out comparisons

For actual submitted error e and orthonormal basis B, use coefficients c = B^T e, out-of-span energy u = ||e-Bc||^2 and geometric energy g = ||e||^2. The projected metric predicts KL as `0.5 c^T K_fisher c`. A complement model adds nonnegative `beta * u`. Fit beta on calibration measured KL minus the projected prediction. The geometric control fits one nonnegative scalar times g. A fixed seed-29 orthogonal rotation of K provides a same-spectrum orientation control with its own single calibrated complement scalar. None uses task labels.

Calibration selects projected Fisher versus Fisher plus complement and one registered radius by scenario-macro relative absolute KL-prediction error at step zero; registered radius order then method name breaks ties. At each continuation step, the denominator floor is `max(median calibration test-arm KL, 1e-12) * 0.001`. All four test arms have equal weight per context. Calibrated scales for later steps use only calibration endpoints. Preserve both radii, all controls, per-arm errors, per-context errors and out-of-span energy rather than reporting only the selected mean.

The locality gate is calibration mean relative Frobenius difference between the two Fisher Gram estimates <= 0.25 at step zero. The exploratory gate additionally requires selected final prediction error below both geometry and rotated controls on both models. Four final contexts cannot establish robust population-level superiority even if this descriptive gate passes. No promotion or weighted learner training is authorized by a numerical gate alone.

Per-method uncertainty uses 2000 seed-11 scenario bootstrap replicates, preserving all four test arms within each sampled context. With only four contexts per partition, intervals are descriptive and not multiple-comparison adjusted. A synthetic end-to-end contract changes only final measurements and requires candidate selection and calibrated scales to remain unchanged.

## Limits, costs and next decision

Held-out contexts receive their own reference probes. This tests whether the measurement procedure and calibrated completion predict new perturbation effects, not whether one learned metric transfers without observing the new reference context. A three-dimensional metric may be locally accurate while missing most real approximation error. A calibrated isotropic complement is a control for that missing coverage, not a learned full-state Fisher matrix.

Report task-choice scores separately from metric-prediction quality; closer reference distributions do not necessarily improve task correctness. Record per-scenario distributions, two-radius stability, rank, projection coverage, matched-probe rejection, memory and elapsed cost. Expensive probing and validation stay outside normal inference. No speedup claim follows from small Gram matrices or artifact size. If either measurement coverage or predictive quality fails, document the failure before training a more complex learner.

## Reproduce

```sh
python3 pocs/agent/alc/sensitivity_study.py fit OLD_TRAIN_RUN SELECTED_RESIDUAL_DIR FIT_DIR
python3 pocs/agent/alc/sensitivity_study.py register BUILD/bin/llama-alc-functional LOCK_DIR QWEN3_FIT QWEN25_FIT
python3 pocs/agent/alc/run_experiment.py BUILD/bin/llama-alc-observe MODEL.gguf CAPTURE_DIR --cases LOCK_DIR/cases.jsonl --capture-only
python3 pocs/agent/alc/sensitivity_study.py evaluate BUILD/bin/llama-alc-functional FIT_DIR CAPTURE_DIR LOCK_DIR OUTPUT_DIR
```

Run model processes serially on the GPU with automatic layer fitting. Preserve all run provenance and do not alter experimental sources during execution.
