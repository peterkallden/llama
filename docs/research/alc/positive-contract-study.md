# Positive contract conditioning and state-transfer study

This registered experiment tests the positive-only contract hypothesis before claiming that a sideband has learned it. The original model and all sideband artifacts remain frozen. No learner update, adapter, grammar restriction, host tool execution or production activation occurs.

## Locked design

Reuse the four DSL source questions and their original responses from the completed shared-DSL study: two training-source questions and two update-held-out questions. Cached original outputs are not regenerated merely to recount the baseline. These familiar historical/paraphrased tasks are diagnostic inputs, not independent evidence of broad generalization.

Use the already extracted contract capsule, current schemas and two parser-verified, intent-checked original training responses. Reject evaluation examples, changed responses or mismatched producer receipts. The capsule's examples never include held-out answers. Explicit intent subsets live in an operator-supplied experimental manifest; they never enter the mathematical implementation or model's held-out prompt.

Lock three conditions before execution:

1. `slot_explanation`: the capsule's explicit slot/value explanation. It includes a short binding illustration, so it is not example-free prose.
2. `verified_examples`: the two complete verified training demonstrations.
3. `combined`: the explanation followed by those same demonstrations.

Each condition adds a system message to the original input. The existing agent presentation still supplies tool instructions and the current catalog model view. Original user text, tool metadata, source partitions and reference model binding are preserved. No historical JSON task is rewritten into DSL and no condition is tuned against the resulting outputs.

## Reference collection and controls

Collect twelve new full-context reference executions (four questions times three conditions) through the existing observer. Use the same GPU-auto, eight-thread, F16-KV, batched-prefix execution as the baseline. Capture endpoint FFN states and full token prefixes, with disabled/observed exact-logit checks. Do not truncate inputs. Preparation receipts retain full messages and model tool schemas.

Generate actual original responses and identity-control responses for every new condition through the existing native probe and real schema-aware DSL parser. Cached logits, checkpoint replay and identity outputs must match exactly. These outcomes measure prompt conditioning, not learning or compression.

## Causal state-transfer control

For each original question, replay its ordinary prefix without the added explanation/examples. Replace its final layer-14 FFN output once with the corresponding conditioned execution's observed state, then continue with the original model and each arm's own greedy tokens. Test all three conditions without selecting a winner. Original/identity controls must reproduce the archived baseline responses and logits exactly.

This is a full-state, unlearned counterfactual. It tests whether the observed behavior can follow one state across the context change, including different prefix lengths/KV histories. It is not a same-context residual approximation, a learned encoder, a production steering mechanism, or proof that equivalent task descriptions have interchangeable activations. A failure at this boundary does not rule out other boundaries or representations.

Only training-source pairs are exported as `cross_context_state_candidate` artifacts, with separate base-before, base-after and conditioned target-after vectors plus both capture fingerprints. They are explicitly not original-reference FFN residual targets and are not ingested by the current continual learner.

## Evaluation and next boundary

Keep parser acceptance, explicit intent-field matches, stop reason and raw text distinct. Intent subset matching permits an optional output alias and ignores object key order; required lists must match completely. Parser-invalid output is not repaired. No dataset is executed and no numerical aggregation result is claimed.

Report every condition on training and held-out questions, plus its ordinary-prefix state-transfer result. Larger prompt cost and fixed token budgets are recorded; do not interpret this as an equal-size compression comparison or a speedup test. No automatic promotion or acceptance policy is introduced.

A successful prompt condition supplies evidence about positive guidance. Successful state transfer would additionally support investigating a separately typed positive behavioral target for a trainable sideband. Neither result by itself establishes learned transfer. If these controls are negative or mixed, document them and retain the current residual learner as a reference rather than silently relabeling cross-context states as its existing observations.

```sh
python3 pocs/agent/alc/contract_learning.py register TRAINING_DIR BASELINE_DIR \
  POSITIVE_CAPSULE.json INTENT_FIELDS.json OBSERVER FUNCTIONAL NEW_OUTPUT
python3 pocs/agent/alc/contract_learning.py run NEW_OUTPUT
```
