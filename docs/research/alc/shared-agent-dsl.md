# Shared agent DSL presentation for ALC references

ALC now reuses the ordinary agent's model-facing tool presentation rather than treating historical JSON fixtures as the production dialect. This is a shared contract seam, not a second formatter or a task-dependent mathematical objective.

## Shared responsibilities

`common_prepare_model_tool_output` owns the existing transformation from messages/tools/tool choice to a textual tool presentation. The agent chat driver and ALC reference adapter both invoke it. It renders through the existing output codec, prepends its system instructions and removes native tools/tool choice from textual requests. Native requests remain unchanged. Invalid textual presentations fail before partial field mutation; the agent's existing tool availability/prevalidation gates remain in place.

`common_tool_definition_to_chat_tool` extracts the existing catalog-to-model projection used by the profile bridge. Profile/registry eligibility stays in the bridge. The pure projection grants no execution authority. The opt-in ALC `builtin_catalog` schema source uses that same projection for explicitly named built-ins, including current flat-DSL annotations. It does not expose all catalog tools to the model, register adapters, resolve a production profile or execute a tool. Turn-specific dataset handle/column enrichment, attachments, memory and the whole agent loop remain outside this bounded study.

The native observer, functional probe and model-free input test link the existing agent-tooling library. Numerical primitives and the learner remain independent of agent tasks and tool dialects.

## Capture input contract

- Legacy inputs without `tool_output_format` preserve their previous native/chat behavior.
- `tool_output_format: "dsl"` selects the shared agent presentation. Explicit tool schemas are retained in provenance and for response parsing, but are not native tools in the rendered chat request.
- `tool_schema_source: "builtin_catalog"` explicitly selects current built-in model projections by the source's tool names. Missing names fail; old schemas are not silently used as fallback.
- Actual already-prepared DSL messages can instead declare `tool_presentation_prepared: true`, `messages`, `model_tools` and DSL format. Their recorded messages are preserved and instructions are not inserted twice. `model_tools` remain verification-only for the model request. This mode rejects a catalog override and native `tools`.
- A JSON response schema cannot be mixed into a textual tool contract.

Preflight records full model messages, model tool schemas and the remaining native-tool count, as well as exact token counts. This makes the dialect visible for review. Template time, thinking setting, KV precision, prefix batching and device placement remain controlled research conditions; this is not a claim that every production generation option is reproduced.

Training and downstream protocols additionally snapshot/bind the shared presentation/projection/catalog sources and adjacent shared execution libraries. Executable hashes alone do not identify dynamically linked codec implementations.

## Source selection and continued learning

A DSL training registration requires an explicit source-case selection. It does not heuristically rewrite JSON prompts or convert JSON answers into DSL. A selection list retains experiment family partitions; an explicit case-to-partition map may assign only producer-unassigned material. Fixed producer partitions, including assigned duplicate aliases, cannot be overwritten. Namespace remains provenance for one shared learner.

The first integration selection uses four existing format-neutral dataset questions with their original wording: two for updates and two for update-held-out DSL evaluation. Four existing plain-language contexts are also held out. The current built-in tool projection supplies the schema/DSL view. These are familiar historical tasks in a new presentation, not independently novel knowledge or a broad generalization benchmark.

Continue the prior v18 learner with its exact replay/RNG state; do not erase or reinterpret earlier JSON-derived replay. Consequently the first update stream has DSL inputs while retained replay remains mixed historical material. Growing the representation or changing the learning objective is outside this integration.

```sh
python3 pocs/agent/alc/train_material.py register MATERIAL PRIOR MODEL OBSERVER NEW_TRAINING \
  --train-group dataset.grouped-aggregation.v1 \
  --evaluation-group qwen.instruction-following.v1 \
  --tool-output-format dsl --tool-schema-source builtin_catalog \
  --case-selection CASE_PARTITION_MAP.json
python3 pocs/agent/alc/train_material.py run NEW_TRAINING
python3 pocs/agent/alc/material_downstream.py register NEW_TRAINING FUNCTIONAL NEW_DOWNSTREAM
python3 pocs/agent/alc/material_downstream.py run NEW_DOWNSTREAM
```

The functional probe uses the existing schema-aware DSL parser on actual free responses and records parse validity, normalized name/arguments and errors. Parser acceptance is separate from task correctness and host execution. A bounded single prompt-end intervention remains the inference experiment; no approximation is activated in production and original model weights stay frozen.

## Defect exposed by the first real preparation receipt

The first diagnostic receipt contained both selected schemas but only `statistics.describe` in the actual system instructions. The pre-existing `common_compact_dsl_schema_supported` predicate required an annotated directive name to equal its host array field. The catalog deliberately declares `measure` for `measures`; the existing schema-aware parser already resolves this alias. The renderer therefore silently excluded a valid `data.aggregate` model view.

The predicate now accepts declared identifier aliases while retaining object-array/slot checks and rejecting duplicate aliases or aliases shadowing another field. The renderer and current catalog projection have regression coverage together, not just independent parser tests. ALC additionally rejects raw DSL captures if any selected tool is unrepresentable, so a partially rendered availability view cannot silently become training material.

The first isolated experiment completed before this audit and is explicitly marked invalid; its learner is not reused. The corrected experiment starts again from the unchanged v18 store. Experiment drivers reject the invalid study as a new training seed or normal downstream source. Historical JSON results remain scoped to their original valid inputs.

## Positive contract-learning follow-up

The user proposed extracting the DSL contract as positive-only teaching material. The current model already receives correct production instructions and an example, but still generates one malformed held-out call. Distinguish stronger prompt conditioning from learning a transferable rule.

A first proposed capsule extracts current schemas/annotations, an explicit binding explanation for the `as` output-name slot and only parser-verified, intent-checked original training responses. Held-out responses remain excluded. This text is not relabeled as an original-reference FFN observation and has not been consumed by a new trainer.

Positive-only learning does not require bad examples, but its objective must reward correct behavior. The current proximal residual regression instead approximates the frozen teacher's own activations and can preserve teacher errors. First test whether the contract explanation/positive examples improve frozen-reference behavior; then define and validate a separate positive behavioral learning objective for the sideband. Correct conditioned/teacher-forced activations are not automatically interchangeable with same-context residual targets. Keep the original weights frozen and evaluate transfer on held-out inputs without feeding task labels into numerical primitives.
