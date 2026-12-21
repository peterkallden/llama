# Adaptive Latent Computation

ALC investigates persistent predictive knowledge about the mathematical behavior of frozen models. H1 (representational redundancy), H2 (transformation predictability), H3 (context-dependent computational redundancy), and H4 (separation of knowledge and weights) remain hypotheses. A successful activation predictor alone does not establish any execution speedup or transferable functional capability.

This branch starts from `feature/llama-agent` at `893152b16974e1974b1fc47920a0433e382278ec`. The initial deliverable is an opt-in, independent research PoC in `pocs/agent/alc`; it introduces no daemon activation policy or changes to model graph construction. Building without `LLAMA_ALC_POC` adds no ALC target. Ordinary inference never installs this observer.

Read [architecture](architecture.md), the [decision record](decisions/0001-reference-observer.md), [mathematical foundation](mathematical-foundation.md), [literature assessment](research-references.md), [experimental contracts](experimental-protocol.md), and [backlog](implementation-plan.md). The [original charter](research-charter.md) records the broader research direction; the implementation status below takes precedence over interpreting that charter as completed work.

## Initial implementation: Phase 1a

The observer captures selected attention and FFN residual boundaries on dense Qwen2/Qwen3 with one token and one sequence per decode. It writes versioned JSONL, full before/after/delta vectors, norms, cosine, token/position/scenario identity, final reference logits, and capture byte counts. Missing boundaries or unsupported shapes fail the run. Only files with a completion record are valid analysis inputs.

The offline NumPy experiment implements training-only PCA/SVD, random projection, zero/mean residual, ridge and low-rank regression, causal last-transformation reuse, and a linear JEPA-inspired dynamics experiment. A fixed, whitened residual PCA teacher supervises a learned input encoder and predictor. A decoder is used only for comparing residual prediction with the baselines. A matching student/predictor/decoder topology trained on direct residual error provides an objective ablation.

This is Mode A statistical analysis plus Mode B offline sideband learning. It is not a LeJEPA reproduction, good-view equivalence learner, autonomous execution optimizer, or standalone distilled model. Source-model weights remain frozen. The Phase 1a observer does not apply learned candidates; the separate Phase 1b PoC applies offline-prepared candidate vectors for shadow evaluation.

## Reproduce

Use the existing agent development build as documented in `docs/agent/agent-build.md`, enabling `-DLLAMA_AGENT_BUILD_POCS=ON -DLLAMA_ALC_POC=ON`. Build `llama-alc-observe` with eight jobs. The optional Python CTest requires NumPy and returns skip code 77 when it is unavailable. No Python dependency is added to the daemon.

```sh
cmake --build BUILD --target llama-alc-observe -j8
python3 pocs/agent/alc/test_experiment.py
python3 pocs/agent/alc/run_experiment.py BUILD/bin/llama-alc-observe \
    /path/to/Qwen3-0.6B-Q8_0.gguf /path/to/new-run-directory
```

Repeat serially for Qwen2.5 1.5B Q4_K_M. The runner requests GPU layers `auto`, uses eight CPU threads and a 128-token context, archives model/binary/case/source fingerprints, runs disabled and observed captures separately, and then fits the offline experiment. Use `--gpu-layers 0` only for an explicitly labeled CPU diagnostic. Do not compare the end-to-end JSON serialization time with ordinary batched inference throughput.

Results and their limits are recorded under [results](results/README.md). Expensive capture files and learned matrices belong in the run directory, not Git.

The next implemented slice is the [Phase 1b functional protocol](functional-protocol.md): complete capture admission, separate predictor-collapse diagnostics, a fixed-target future-state experiment, exact arithmetic fixtures and shadow FFN continuation. It measures forced-choice outcomes and three-step logit/KV effects; it does not skip FFN computation or implement production activation.

The [Phase 1c conditioning study](conditioning-protocol.md) investigates the remaining linear optimization gap, with calibration-only solver selection and a fresh locked evaluation. Source snapshots are archived automatically for new runs.

The next research checkpoint is [functional sensitivity validation](decisions/0002-validate-functional-sensitivity.md). It records the FlyDelta lessons and requires evidence that a sensitivity estimator predicts held-out functional error before using it to train weighted condensation.

The first measurement failed its local stability gate on both quantized models. See [the numerical diagnosis and next boundary](decisions/0003-quantized-sensitivity-scale.md): the next step is scale validation on quantized execution, with separately labeled floating controls, before weighted learner training.

The [scale-aware protocol](scale-protocol.md) preserves local central differences, finite KL response and stable-interval aggregation as distinct measurements. The [initial scale study](results/2026-12-16-scale.md) retains its held-out failures and signed-response coverage gaps. A separately locked practical-amplitude extension uses eight new final tasks; no weighted learner follows before measurement validation.

The practical-amplitude follow-up is complete. [Decision 0004](decisions/0004-scale-aware-measurement.md) records the positive ranking evidence, failed absolute/orientation controls and separate precision limitations. Those historical results required independent-direction validation before weighted training; the subsequent checkpoint below records the fresh outcome.

The [generic C++ calibration module](functional-calibration.md) implements scale discovery, callback-based response measurement, separate coefficient/margin fitting and independent rank/bound validation. The offline calibration tool consumes numeric profiles, and the opt-in native adapter measures fresh profiles through checkpoint-restored reference callbacks. Historical replay remains separate from fresh model evidence and production integration.

The [fresh independent calibration study](results/2026-12-17-independent-calibration.md) passes the frozen ranking criterion for Qwen3 L0 and Qwen2.5 L14 only. [Decision 0005](decisions/0005-independent-finite-calibration.md) permits a bounded [finite-metric condensation comparison](finite-condensation-protocol.md) in these scopes, with separately reserved final contexts and equal compact parameter budgets. It does not activate inference approximations.

The [first finite-metric condensation results](results/2026-12-17-finite-condensation.md) are complete. At equal compact bytes, the functional latent variant has higher endpoint KL but lower continuation mean KL than ordinary PCA in all four bounded comparisons. [Decision 0006](decisions/0006-first-finite-condensation.md) records the intervals, task tradeoffs and smaller new-error scales; no consistent overall superiority or production promotion is established. Generic matrix fitting remains separate from task fixtures.

The next [candidate-scale and trajectory measurement protocol](measurement-transfer-protocol.md) uses the frozen compact/full candidates, fitting-error-derived scales and separately normalized output distributions at four token steps. The retired GPU pilot preserves legacy numeric output exactly; the research run keeps new final values separate from the consumed condensation final cases.

The [candidate-scale measurement results](results/2026-12-17-measurement-transfer.md) are complete. None of the four model/metric pairs passes the frozen independent ranking gate, so no conditional weighted learner is trained. [Decision 0007](decisions/0007-candidate-scale-trajectory-validation.md) separates scale coverage, limited rank-8 basis coverage, same-budget ordering and the interpretation of within-span rotation. The next measurement design balances candidate-budget coverage before another representation comparison.

[Generic Pareto selection](pareto-selection.md) is integrated into the condensation and measurement-transfer evaluations. It reports measured size/error frontiers and, only with an explicit policy, the smallest feasible representation. Bounds and tie priorities are configurable; no candidate is selected by default and no inference approximation is activated.

The [balanced-budget measurement sweep](results/2026-12-17-balanced-measurement.md) and [ADR 0009](decisions/0009-balanced-measurement.md) distinguish functional forecasting, additional spatial information and actual size/behavior tradeoffs. Pareto reporting uses measured outputs, not sensitivity forecasts.

The [offline scalar-context compression comparison](results/2026-12-17-context-compression-offline.md) saves equal-budget geometric/context-weighted predictors using existing observations, with zero new model executions. [ADR 0010](decisions/0010-offline-context-compression.md) separates new KL forecasts from previously measured behavior.

The [actual context-weighted downstream confirmation](results/2026-12-17-context-downstream.md) evaluates the saved offline predictors at identical bytes with cached references. [ADR 0011](decisions/0011-context-downstream-confirmation.md) records actual KL/task tradeoffs and the updated measured Pareto frontiers; prior forecast improvements are not assumed to be actual behavior improvements.

The [responsibility refactor](decisions/0012-responsibility-refactor.md) preserves numerical and measured outputs while extracting shared artifact, numerical, runtime and evaluation components. See [code ownership and stable entry points](code-structure.md).

The first [continual sideband component](continual-sideband.md) learns from original-reference observations using bounded replay and versioned updates of existing predictors. [ADR 0013](decisions/0013-continual-sideband-learning.md) records request pinning, restart/rollback, exact artifact import, unchanged budgets and the remaining production/generalization work.

The [continual stream diagnostics](results/2026-12-17-continual-stream.md) compare frozen/no-replay/replay sidebands at unchanged bytes over three updates. [ADR 0014](decisions/0014-continual-stream-diagnostics.md) separates geometric retention, actual distributional error, answer changes and replay/history cost.

- [Longer continual stream registration and execution](continual-long-stream-protocol.md): completed; see [measured twelve-update results](results/2026-12-17-continual-long-stream.md).

- [Shared learning-data import](learning-data-import.md): one ALC across namespaces; existing FlyDelta/offline formats, first historical-data import and explicit target/readiness boundaries.

The [imported-material training driver](imported-residual-training.md) now connects full source contexts to frozen-model FFN references and warm continual updates with replay. It uses one shared learner, explicit source-family holdout and immutable versions; preference objectives and capacity growth remain separate.

The [frozen imported-context downstream comparison](imported-downstream.md) reuses the saved before/after checkpoints and original captures. It separates reference-forced distribution measurements from independent greedy answers after a single prompt-boundary intervention.

The [shared agent DSL integration](shared-agent-dsl.md) supersedes JSON fixtures as the intended model-facing learning path. Agent and ALC reuse the same tool-presentation and catalog projection helpers; historical JSON results remain scoped to their original inputs.

The [positive contract controls](positive-contract-study.md) and [positive state-target pilot](positive-state-learning.md) distinguish extra-prompt effects, exact state transfer and learned condensation. [Measured results](results/2026-12-18-positive-contract-learning.md) show that positive demonstrations and exact state transfer correct the diagnostic failure, while the equal-size learned candidates do not.

[Cross-context contrast correction](contrast-state-learning.md) adds a separate typed learning objective with original-reference replay. The [measured pilot](results/2026-12-20-contrast-state-learning.md) records near-equivalence to the absolute-state learner in the fixed basis and no DSL repair.

[Verified FlyDelta repairs and bounded encoder/decoder growth](verified-repair-learning.md) now have a [measured positive-target pilot](results/2026-12-20-positive-repair-growth.md): one training repair learned after appending one axis, with separate fixed-size, contrast and exact-state controls. This does not establish independent repair generalization or production activation.

[Natural repair study and continual growth selection](natural-repair-study.md) adds source readiness, task/family partitions, native evaluation wiring and observed-behavior size selection. The scoped source audit found no qualified natural study population; model-free orchestration verification is separate from the still-unrun independent model experiment.

## Documentation language

Write project documentation and authored report text in English. Preserve recorded
prompts, model responses and other verbatim source evidence in their original
language; translate surrounding explanations rather than the evidence itself.

The [general workflow/source-claim automation](general-workflow-and-grounded-claims.md)
reuses existing verifiers and preserves explicit proof scopes. Its
[controlled integration results](results/2026-12-21-general-workflow-and-claims.md)
separate passing engineering checks from actual model qualification and pending data.
