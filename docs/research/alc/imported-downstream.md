# Frozen downstream comparison after imported-material training

The operator-invoked `material_downstream.py` driver compares the exact pre-update and final artifacts saved by `train_material.py`. It does not open a learner for updates, fit parameters, choose a checkpoint or generate new evaluation cases. Both predictors have the same FP32 parameter budget. Original model weights stay frozen; no production path is changed.

## Reference and intervention

Reuse every recorded input, full token prefix and FFN before/after state from the completed training study. The existing native functional probe now optionally uses structured chat inputs through the same formatter, a registered prefix batch and a larger bounded context. Defaults preserve the legacy raw-text, single-token prefill path. The source family holdout remains excluded from the preceding updates; these are not independently novel historical contexts.

For each input, full original execution must reproduce the cached endpoint logits exactly. Sequence checkpoints, rewind replay and identity replacement must also have exactly zero logit differences. Cache precision and layer/device placement must match the capture. A missing, duplicate, repartitioned or incomplete record invalidates the report. Bindings cover training receipts, cases, capture, frozen artifacts, execution binary, original model and producer sources.

The intervention occurs once, after the prompt's final layer-14 FFN: replace its output with `before + predicted_residual`. The next layer is the existing residual-patch seam. This remains shadow replacement after computing the original FFN, not a skipped computation or production speed test. Every later token uses the original model without further sideband predictions.

## Two separate observations

1. Compare full-vocabulary logits, KL(reference || candidate), top-1 agreement and top-10 overlap at the prompt endpoint and three subsequent original-greedy-forced tokens. At matching prefixes, these measure distribution preservation and propagation from the single intervention.
2. Restart from the same prefix and let original, identity, before-update and after-update arms each follow their own greedy tokens. Stop at model EOG or the registered token budget. Record full tokens, decoded text and stop reason. Identity free responses must match the original exactly. These responses can diverge; no cross-prefix KL is computed on divergent completions.

Free generation uses no sampling, grammar constraint, host tool execution or original FlyDelta acceptance workflow. Native tool schemas/tool choice influence the prompt; the report preserves raw generated tool-call text. A length-limited response is reported as such, never silently treated as complete. No tools are actually called and no dataset aggregation is executed.

Response equality to the original is a preservation measure, not correctness. Expected behavior must be assessed against each input's own instruction. Some historical control prompts explicitly request `statistics.describe` instead of grouped aggregation, and must not be scored wrong merely for following that instruction. Tool-format validity, semantic operation and mathematical result correctness are distinct. These cases do not provide real dataset results for judging the final aggregation value.

## Invocation

```sh
python3 pocs/agent/alc/material_downstream.py register TRAINING_DIR \
  BUILD/bin/llama-alc-functional NEW_OUTPUT --response-tokens 128
python3 pocs/agent/alc/material_downstream.py run NEW_OUTPUT
```

Registration locks all artifacts before execution; the execution-started marker prevents implicit resume. The report retains both training-context and held-out-context results without using them for selection or training.
