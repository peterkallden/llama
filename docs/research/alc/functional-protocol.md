# Phase 1b: bounded functional continuation

## Fixed experiment

Use the supplied Qwen3 0.6B and Qwen2.5 1.5B models serially with automatic GPU fitting, eight CPU threads and a 128-token context. Freeze middle-layer FFN 14, rank 32 and seed 11 before reading the new evaluation results. The arithmetic fixture contains 32 distinct underlying problems: eight discovery, twelve train, four calibration, four validation and four final evaluation. Each split has equal numbers of A and B answers. The exact integer verifier supports addition, subtraction, multiplication and remainder, checks rendered prompts against task metadata, and rejects ambiguous options. This is a local benchmark verifier, not a model judge or general agent evaluator.

The capture/learning runner records the two single-token answer-label IDs using the source tokenizer. All labels must tokenize to exactly one token. It observes reference execution as before and trains on the training partition only. A second latent experiment explicitly predicts the upcoming FFN output (`after`) from its input, using a training-only fixed PCA target encoder. This differs from the original within-operation residual (`delta`) objective. Its parameters and target mean are stored in a separate future-state artifact.

The reader now requires every advertised layer, both operations, and every position from zero through each recorded logit endpoint. It also checks consistent token identities and the equality of attention output with FFN input. A complete marker alone cannot admit missing activations. Decoder/encoder versions and capture identity remain model-bound; no cross-model bridge is trained here.

## Proposals and execution

`functional.py` prepares all validation/evaluation scenarios, without selecting cases by their outcomes. At each scenario's last prompt token it proposes a full replacement for the input of layer 15, which is the output of layer-14 FFN. Proposed vectors use the source reference FFN input from the fingerprinted capture. Arms are identity, zero residual, training mean, linear ridge, PCA ridge, direct-objective bottleneck, residual-latent predictor and future-state latent predictor. Two pairs of directional perturbations use a fixed unit vector and radii 0.001 and 0.0005 times max(1, reference output norm).

`llama-alc-functional` uses the existing layer-input capture and request-scoped residual replacement APIs. It does not change model graph construction or production policies. It checks the unpatched layer input against the source observation, requires the patch-applied receipt, and retains patch values and flags through synchronized decode. The hook is cleared with RAII before further token execution. The original FFN has already run: this is a shadow quality probe and cannot demonstrate saved FFN work or net speedup.

The context must support exclusive single-sequence last-token rewind. Unsupported memory, including unsupported sliding-window/shared configurations, is rejected. First decode the complete reference prefix, rewind only its last position, decode it again, and require matching logits within the project's existing replay tolerance (absolute 1e-4 plus relative 1e-4). Each candidate starts from a cleared KV cache and replay of the exact same prefix. The identity replacement must match the reference at all four compared endpoints. No candidate cache state is reused by another arm or scenario.

Continue each arm with three tokens chosen greedily by the unmodified reference. Candidate KV state persists during those three steps. Thus distribution differences measure propagation under identical future inputs, not free-running answer quality. After each arm the entire prefix is reconstructed; last-token rewind is not misrepresented as restoration of an arbitrary multi-token branch.

## Measurements and interpretation

At each of the four endpoints measure full-vocabulary KL(reference || candidate), logit max error/RMSE, top-1 agreement and top-10 overlap. At the prompt endpoint separately score the higher-logit A/B label against the exact arithmetic answer. Also record how much unrestricted output probability lies on those two labels: forced-choice accuracy is not a claim that the model would freely emit that answer.

The results ledger additionally reports whether the unrestricted highest-logit next token equals the correct declared label. This still scores only the first answer token, not a complete free-generated answer. Raw-text prompts do not apply the models' chat templates, so disagreement may reflect prompt/label preference as well as arithmetic behavior. All eight discovery cases for both models had an unrestricted highest-ranked token among the two declared labels.

Central finite differences measure the norm of the downstream-logit directional derivative for the two radii. They are empirical local sensitivity measurements, not full Jacobians, quality guarantees or safe-acceptance bounds. Evaluate validation and final evaluation separately. Four final scenarios are insufficient for a general capability claim; the full per-case comparisons remain in the report.

Discovery outcomes from the two models can be categorized as both correct, Qwen3-only correct, Qwen2.5-only correct or both incorrect. Keep all categories and all held-out cases. Do not select or tune a predictor using final-evaluation disagreement cases. Teacher/student transfer and verified tool-selection workflows remain later work.

## Reproduce

Build `llama-alc-observe`, `llama-alc-functional` and `test-agent-alc-functional` under `LLAMA_ALC_POC=ON`. Use NumPy for the offline scripts.

```sh
python3 pocs/agent/alc/task_cases.py
python3 pocs/agent/alc/run_experiment.py BUILD/bin/llama-alc-observe MODEL.gguf NEW_CAPTURE_RUN \
    --cases pocs/agent/alc/task-cases.jsonl --dimensions 32 --seeds 11 --future-layer 14
python3 pocs/agent/alc/functional.py BUILD/bin/llama-alc-functional NEW_CAPTURE_RUN NEW_FUNCTIONAL_RUN
```

Repeat serially for the other model. The functional run binds model, binary, probe file, source capture, residual/future sidebands and cases, and checks inputs again after execution. Only a completion-marked result with all scenarios, arms, continuation steps, replay receipts and sensitivity pairs enters the summary. Artifacts remain experimental and ineligible for production.
