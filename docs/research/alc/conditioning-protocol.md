# Phase 1c: linear optimization and conditioning

## Confirmed gap and bounded correction

The Phase 1b future-state learner minimizes latent MSE with a linear encoder E and predictor P: `prediction = X E P`. This has the same expressive capacity as a single linear matrix B: any B is represented by E = B and P = I. The factorization introduces no extra linear expressivity. It can, however, change finite-step optimization.

Training and calibration diagnostics show a large gap between the 200-step Adam model and closed-form fits with the same rank-32 target encoder and decoder. A minimum-norm fit nearly eliminates training latent error; ridge retains a small regularization error and performs slightly better on calibration. The decoder's oracle reconstruction error is much smaller than the learned future-state error. Thus neither latent dimension alone nor decoder reconstruction explains the large observed prediction error.

The Adam gradients are now shared by the learner and a finite-difference regression check. The original seed-11 parameters are reproduced before any candidate is selected. This distinguishes an optimization gap from an implementation change or an incorrect derivative. The legacy input matrices have numerical condition numbers around 3e4-4e4 at a relative 1e-8 cutoff, and decoder directions have widely differing norms. These observations motivate conditioning diagnostics; they do not isolate a unique cause of slow Adam convergence.

Fit four declared methods using only Phase 1b training observations: archived Adam-200 latent objective, archived Adam-200 direct objective, ridge with penalty 0.01, and minimum-norm least squares with rcond 1e-8. Legacy normalization, target PCA, decoder and rank remain fixed. New fits store E = solved coefficient and P = identity, so there is no larger secondary model. This is a fitted sideband, not a claim of learning-free optimization or a complete LeJEPA implementation.

An invertible diagonal change of target coordinates is also checked. Rescale both the target and the inverse decoder; closed-form ridge then produces the same decoded predictions up to numerical precision. This is an algebraic control, not a second independent candidate or proof that arbitrary learned target encoders are equivalent.

## Selection and new evaluation

Select the method with the lowest scenario-macro output MSE on the four old calibration scenarios; method name breaks ties. Store the complete table, source/candidate fingerprints, solver parameters, legacy loss trace and source bytes. Previously observed validation/final results do not enter this selection. The old final evaluation is retired for this method iteration.

Only after both model selections are saved, create `lock.json` with the selected artifact hashes, seven arm names and a new twelve-case fixture. Four cases are validation and eight are final evaluation. Every underlying arithmetic problem differs from all old cases: old first operands were at most 100, new ones are 103-136. Both partitions balance answer labels and cover the four operation families. This tests new problems in the same prompt/task family, not a new domain.

Capture the new inputs in disabled/observed reference modes with `--capture-only`. Do not fit on these captures. Proposal preparation takes a training run and an observation run separately, verifies model/layout compatibility, binds the chosen sideband to the locked selection, and obtains all prediction inputs from the new reference capture. All declared new cases are evaluated, with no case selection based on disagreement or outcome.

The seven arms are identity, zero residual, full residual ridge, input-PCA residual ridge, the old residual latent predictor, the old future-state latent predictor, and the calibration-selected future-state predictor. The fixed C++ continuation engine, layer 15 replacement, identity/replay controls and three reference-forced future tokens are reused. Sensitivity pairs were already studied in Phase 1b and are not repeated. The result reader requires the complete Cartesian product of declared scenarios, arms and four endpoints; it does not infer a smaller contract from whichever rows happen to be present.

All actual source bytes are archived automatically before capture and functional execution. The core C++ code and executable are unchanged by this Python-only iteration. The frozen model still executes its full FFN before a shadow replacement. Net speedup, production activation, semantic good-view learning, SIGReg/EMA and cross-model transfer remain outside this experiment.

## Reproduce

```sh
python3 pocs/agent/alc/conditioning.py fit OLD_QWEN3_RUN QWEN3_SELECTION
python3 pocs/agent/alc/conditioning.py fit OLD_QWEN25_RUN QWEN25_SELECTION
python3 pocs/agent/alc/conditioning.py lock LOCK_DIR QWEN3_SELECTION QWEN25_SELECTION
python3 pocs/agent/alc/run_experiment.py BUILD/bin/llama-alc-observe MODEL.gguf NEW_CAPTURE \
    --cases LOCK_DIR/cases.jsonl --capture-only
python3 pocs/agent/alc/conditioning.py evaluate BUILD/bin/llama-alc-functional \
    OLD_MODEL_RUN NEW_CAPTURE MODEL_SELECTION LOCK_DIR NEW_FUNCTIONAL_RUN
```

Run the model processes serially with GPU access and automatic layer fitting. Preserve the selected weights and lock before starting the new evaluation; source changes during execution invalidate the run.

## Residual follow-up and implementation boundary

The follow-up repeats the same four-method selection for `delta` rather than `after`, with the same archived rank-32 teacher, decoder, training observations and calibration scenarios. No method is selected using the previous final results. The seven arms retain the reference, zero, full residual ridge, input-PCA ridge and both archived latent predictors; the selected arm becomes `conditioned_residual_latent`. Use `fit --target delta` and `lock --first-operand 143`. The twelve new tasks use first operands 143-176, disjoint from both previous fixtures, with four validation and eight final cases. This remains a same-family bounded experiment, not evidence of agent-domain generalization.

The numerical implementation is independent of these cases. `fit_linear_dynamics` accepts arbitrary finite input/latent-target matrices and explicit solver settings; `predict_dynamics` applies stored normalization, encoder, predictor and decoder to one vector or a batch. Neither routine reads task identities, prompts, choices, answers, split names, layer numbers or model names. Model/layout compatibility remains the artifact adapter's responsibility. Residual addition belongs to the target adapter, not the numerical predictor. Contract tests use unrelated random maps with different input, latent and output dimensions.

`task_cases.py`, fixture generation, fixed rank/seed, solver selection and arithmetic scoring remain experimental scaffolding. They are not inference routing or production policy. Reusable mathematical code should retain this separation when integrated with native backend execution; the current NumPy PoC is not itself a production daemon implementation.
