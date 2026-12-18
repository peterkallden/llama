# Shared agent DSL path: implementation and first controlled run

ALC and the ordinary agent now share tool-presentation preparation and catalog-to-model projection. Reference capture uses current DSL instructions/model schemas, and actual generated answers use the existing schema-aware DSL parser. Generic numerical learning remains unchanged. This establishes the interface integration; the small warm update does not establish improved answers.

## Existing defect exposed and corrected

The first recorded preparation contained two schemas but only `statistics.describe` in its model-facing instructions. The pre-existing support predicate required a directive to equal the host array name, incorrectly rejecting the catalog's `measure` alias for `measures`. The existing parser already supported this alias. The renderer consequently dropped valid `data.aggregate` availability.

The generic support predicate now accepts valid declared aliases, while rejecting invalid identifiers, duplicate aliases and aliases shadowing another property. Object-array and slot validation remain in place. Regression tests cover schema support, rendered inclusion and the actual catalog projection together. ALC also rejects an incomplete raw DSL tool view before reference collection/learning. Profile/registry authority is not changed.

The initial isolated experiment completed before its preparation receipt was audited. It is marked invalid, excluded from continuation and downstream study registration, and retained only as diagnostic evidence. The corrected run starts again from the unchanged v18 store. No original weights or active production inference are modified by either experiment.

## Corrected study

Use existing, explicitly selected format-neutral source questions without rewriting their wording or converting old JSON answers:

| Partition | Question |
|---|---|
| DSL training | For dataset://local/sales, show the total amount for each region. |
| DSL training | Describe the distribution of the amount column in dataset://local/sales. |
| DSL update-held-out | For dataset://local/sales, compute the sum of amount grouped by region. Use data.aggregate with group_by region and a sum measure for amount. |
| DSL update-held-out | Calculate total amount per region in dataset://local/sales. For this grouped total, use data.aggregate and sum the amount field for each region. |

Four earlier plain-language contexts are also excluded from updates. These are familiar historical smoke tasks, not novel independent contexts. Dataset handle/column enrichment, attachments, memory, full planning and host tool execution are outside this bounded study. Already-prepared full generation messages have an explicit supported input contract for later capture reuse without duplicate presentation.

Qwen2.5 1.5B Q4_K_M, SHA-256 `1adf0b11065d8ad2e8123ea110d1ec956dab4ab038eab665614adba04b6c3370`, FFN layer 14, width 1536. Prefix batch 128, F16 KV, eight CPU threads and GPU-auto (24 layers on CUDA0). Maximum full input is 615 tokens within a registered 2048-token context. Both selected tools appear in all four DSL model views; native-tool count is zero. Actual model messages and model tool schemas are saved in preflight receipts.

Continue v18 to v19 with two fresh original-reference same-execution FFN pairs, eight sampled historical replay observations, penalty 0.02 and unchanged rank/decoder/normalization. Seen references increase from 134 to 136. Parameter storage remains 110,628 FP32 bytes; replay capacity is 16 and active version retention is four. The historical JSON/raw-text replay is intentionally preserved. The existing unbiased reservoir selects neither of these two fresh references for retention (0/16 new DSL pairs); both remain archived in the research capture and influenced the persisted encoder update. This is not a full migration of the replay distribution or a guarantee of long-term retention.

## Actual answers

For the first training question, original, v18 and v19 all produce:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount total_amount
group_by: region
```

The actual shared parser normalizes this to `data.aggregate` with the stated dataset, group `region`, and a sum of `amount` named `total_amount`. The describe question produces:

```text
open! statistics.describe
dataset: dataset://local/sales
columns: amount
```

All three variants parse in 3/4 DSL contexts: 2/2 training and 1/2 update-held-out. The three parsed calls also match the visible operation and intent fields in the experimental prompt audit; output aliases are optional. No call is executed and no aggregation value is claimed.

One held-out case is syntactically invalid in the original and both sideband variants. Original emits `group_by: region region` without quoting the whitespace-containing value. V18/v19 emit:

```text
measure: sum amount as total_amount
```

The declared slots are function, column and optional output-name value. This supplies four positional values; valid forms include `measure: sum amount total_amount` or named `as=total_amount`. The real parser rejects the generated line. No heuristic repair or permissive parsing was added to improve this score.

All eight v18/v19 free responses are token-for-token identical. The valid held-out aggregation can reorder `group_by` and `measure` relative to the original without changing its normalized call. The four plain-language responses remain appropriate single-sentence replies under manual prompt-relative inspection. Thus this update demonstrates neither a new syntax correction nor a visible answer-quality improvement.

## Measurements at equal size

Mean per-coordinate FFN residual MSE and mean original-to-candidate KL. Continuation averages steps 1–3 under identical original-greedy-forced prefixes; free responses instead follow their own tokens.

| Cohort | Count | MSE v18 | MSE v19 | Endpoint KL v18 | Endpoint KL v19 | Steps 1–3 KL v18 | Steps 1–3 KL v19 |
|---|---:|---:|---:|---:|---:|---:|---:|
| DSL training | 2 | 0.254462649 | 0.253397873 | 0.000309550 | 0.000848615 | 0.001556120 | 0.001220960 |
| DSL update-held-out | 2 | 0.251198089 | 0.250477412 | 0.000883494 | 0.000836878 | 0.000019097 | 0.000014666 |
| Plain update-held-out | 4 | 0.365105824 | 0.366475746 | 0.395740996 | 0.410126636 | 0.049250921 | 0.059683288 |

Prior retained replay MSE changes from 0.022564960 to 0.022550483 on 16 references. It participates in training and is not an independent forgetting benchmark. Values across different cohorts are not measures of comparative task quality/difficulty. Endpoint and continuation changes are mixed, and all observed free answers remain unchanged across the update.

## Integrity, scope and validation

Disabled/observed capture logits match exactly. All eight functional original endpoints reproduce their cached reference logits exactly; checkpoint, rewind and identity comparison rows have zero logit error. Identity free responses match the original exactly. All 32 generated responses reach EOG within the 128-token cap. Original model and prior learner hashes remain unchanged; pinned v18 and final restart equality pass. The experiment applies one prompt-end FFN-output replacement followed by original-model computation, not continuous per-token sideband inference or standalone execution.

The agent runtime host and affected PoC targets build. Five focused CTests pass (four native, plus the Python entry executing 96 tests); type checks pass. The actual corrected GPU reference/training run and eight-context GPU downstream run complete. Update/publication takes 0.73 seconds; full reference/training driver takes 110.62 seconds and downstream driver 154.74 seconds. These include controls and serialization, not production throughput or speedup evidence.

Next collect a broader stream of actual prepared DSL requests through this contract, keeping source identity and approval separate from output quality. Replay retention/distribution, grammar adherence, capacity growth and later preference objectives require their own explicit studies. Historical JSON results remain valid only for their recorded interface.
