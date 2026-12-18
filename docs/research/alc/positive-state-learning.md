# Positive state-target learning pilot

After the [positive contract controls](positive-contract-study.md), fit actual small candidates rather than calling a prompt effect learned knowledge. This is a separate, explicitly typed objective. It does not weaken the existing continual learner's requirement for original-reference FFN observations.

## Target and objective

For each training-source question, obtain its ordinary FFN input `b`, ordinary output and conditioned output `t+` from the sealed reference captures. A conditioned state is eligible only when its training-source reference response and its direct transfer into the ordinary prefix both pass the registered parser/intent checks and finish at EOG. All conditions qualifying on training sources are fitted; held-out outcomes never select the condition or hyperparameters.

The target is the conditioned after-state, not a purported actual residual from the ordinary context:

```
L = sum_positive ||b + predictor_phi(b) - t+||^2
  + sum_replay w * ||b + predictor_phi(b) - actual_after||^2
  + lambda * ||phi - phi_parent||^2
```

This is geometric regression toward a functionally verified state target. It is not token-level supervision, direct functional-loss optimization, JEPA equivalence proof or a guarantee of correct generation after compression.

Reuse `numerics.incremental.update_predictor`, the current model artifact and bounded replay sampling. Update only the encoder/full regression matrix. Preserve decoder, normalization, target mean, rank and parameter bytes. Original model weights and the parent artifact remain frozen. Positive pairs use `cross_context_state_candidate` provenance with both source captures; original replay still passes `normalize_observation` and cannot be relabeled as positive-view data.

## Registered pilot

Start every candidate from the same v19 artifact. Use two verified positive training pairs per condition and the same eight historical replay references, sampled once from a copy of the stored RNG state. Retain the existing penalty 0.02. Freeze every artifact before native evaluation. Save independent immutable experiment versions with parent fingerprints and objective metadata; do not modify or publish into the original-reference continual store.

Measure all candidates in the ordinary input context without additional examples. Compare against frozen v19 at exactly the same bytes. Cached original endpoints, identity replay/free responses and the frozen v19 endpoint metrics/answers must reproduce exactly. Parser acceptance, explicit intent subsets and full response text remain separate from geometric target error. No host tool is executed.

The four questions are consumed historical diagnostics (two source-training and two source-evaluation), not independently novel task families. The earlier full-state transfer is an unlearned control using the exact case's state, not a compact predictor or fair standalone size baseline.

```sh
python3 pocs/agent/alc/positive_state_learning.py register POSITIVE_STUDY NEW_OUTPUT
python3 pocs/agent/alc/positive_state_learning.py run NEW_OUTPUT
```
