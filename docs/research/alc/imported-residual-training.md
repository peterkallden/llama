# Continual residual training from imported material

This research driver connects the shared material importer to the existing continual sideband. It continues an existing predictor and its replay/RNG state; it does not train an original language model or create a learner per namespace. Original model weights remain frozen. No production inference path is changed.

## Reference contract

`runtime/material_training.py` verifies the immutable import and prepares distinct full chat inputs from available, non-positive-only teaching relations. Source family partitions are explicit CLI arguments, never inferred from task meaning or answers. Producer partitions cannot be reassigned. Exact inputs shared across training/evaluation fail registration. Generation length is excluded from prompt-only deduplication; every source and role remains an alias. Namespace is provenance only.

Imported cross-context layer-input vectors are not residual targets. The observer executes each complete context with the original model and obtains FFN input/output from the same execution. Structured messages, native tools and tool choice use the existing chat formatter/tokenizer. Template time is fixed and thinking disabled. This is a newly recorded reference execution, not a claim to reproduce every historical FlyDelta invocation setting. Inputs exceeding the registered bound fail rather than truncate.

Opt-in endpoint capture batches the prefix, clears KV per context and captures only the final position. The new capture layout carries the complete token prefix and validates identical prefix identity across operations/layers. Legacy observer defaults and capture layout remain supported. Separate disabled/observed executions must produce exactly identical endpoint logits before learning begins.

## Learning and evaluation

Registration binds model, binary, case inputs, source code and prior store contents. Execution copies the complete prior learner into one experiment-owned active store. Its encoder update, fixed decoder/normalization/rank, replay reservoir, version retention, request pinning and persistence reuse the existing implementation. Each fresh training observation is admitted once. Held-out observations are measured but never ingested. Original prior store and model hashes are rechecked after execution.

Each batch publishes an immutable version. The bounded active store retains its configured number of versions; the research run separately archives every new parameter checkpoint. The pre-update predictor remains pinned and unchanged, and the final predictor is checked after reopening the store.

Reported train, held-out and prior-replay MSE measures geometric FFN residual prediction only. It does not measure answer correctness, behavioral preference, downstream KL, or standalone knowledge. The retained replay sample is a small diagnostic of remembered references, not a complete historical holdout. Positive-only and positive/negative objectives, capacity growth, broader independent contexts and downstream answer evaluation remain separate work.

## Run

With NumPy installed, register before running:

```sh
python3 pocs/agent/alc/train_material.py register MATERIAL PRIOR MODEL BINARY NEW_OUTPUT \
  --train-group TRAIN_FAMILY --evaluation-group HELD_OUT_FAMILY \
  --batch-size 4 --max-prompt-tokens 2048
python3 pocs/agent/alc/train_material.py run NEW_OUTPUT
```

GPU layers default to `auto`; eight CPU threads and F16 KV are recorded. An execution-started sentinel prevents accidental repeated ingestion. A failed reference capture does not authorize learning on partial data.
