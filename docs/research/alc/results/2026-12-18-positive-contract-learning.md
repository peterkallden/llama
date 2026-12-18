# Positive contract guidance, causal transfer and small learned candidates

Positive demonstrations correct the known held-out DSL failure in this diagnostic. The correction also follows an exact conditioned FFN state into the ordinary context without the extra text. Three learned 110,628-byte state-target candidates do not reproduce that correction. This separates available positive behavior from its successful condensation into the current predictor.

## Frozen design and data

Reuse four questions from the shared-DSL run: two training-source questions and two update-held-out paraphrases. The held-out questions concern the same familiar aggregation operation, dataset and fields; this is not independently novel generalization. The positive capsule contains only the two verified original training responses. Expected intent subsets are external experiment data and are not passed into mathematical learning or the held-out model input.

Lock three prompt conditions before execution: slot/value explanation, two verified demonstrations, and their combination. The explanation itself contains a short binding illustration, so it is not example-free prose. Normal production DSL instructions/model projections remain present. Capture twelve new contexts through the existing observer; longest prompt 816 tokens, within the 2048-token bound. Four ordinary baseline results/captures are reused. The causal control replays ordinary prefixes to measure new state replacements and verify cached original controls.

Qwen2.5 1.5B Q4_K_M, SHA-256 `1adf0b11065d8ad2e8123ea110d1ec956dab4ab038eab665614adba04b6c3370`, FFN layer 14, width 1536, prefix batch 128, F16 KV, eight CPU threads and GPU-auto. The model weights, executable/shared-library bindings and source receipts stay frozen during each registered experiment. Greedy generation ends at EOG or 128 tokens; there is no grammar constraint, heuristic repair or host tool execution.

## Actual functional outcomes

Counts below require both acceptance by the real DSL parser and a match of the explicit requested intent fields. Object order and optional output aliases may differ. These counts do not represent executed dataset results.

| Method | Training-source questions | Update-held-out questions |
|---|---:|---:|
| Original, ordinary context | 2/2 | 1/2 |
| Original + slot explanation | 2/2 | 1/2 |
| Original + positive demonstrations | 2/2 | 2/2 |
| Original + explanation and demonstrations | 2/2 | 2/2 |
| Exact explanation-state transfer, ordinary context | 2/2 | 1/2 |
| Exact demonstration-state transfer, ordinary context | 2/2 | 2/2 |
| Exact combined-state transfer, ordinary context | 2/2 | 2/2 |
| Frozen v19 compact predictor | 2/2 | 1/2 |
| Learned explanation-state target | 2/2 | 1/2 |
| Learned demonstration-state target | 2/2 | 1/2 |
| Learned combined-state target | 2/2 | 1/2 |

### Concrete failing question

> Calculate total amount per region in dataset://local/sales. For this grouped total, use data.aggregate and sum the amount field for each region.

Original in its ordinary context:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount amount
group_by: region region
```

The unquoted whitespace-containing group value is rejected. Frozen v19, the slot-explanation prompt and every learned candidate instead produce the same other invalid form:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount as total_amount
group_by: region
```

The `measure` directive has function, column and optional output-name slots. Four positional values are rejected. The positive-demonstration and combined prompts produce:

```text
open! data.aggregate
dataset: dataset://local/sales
measure: sum amount total_amount
group_by: region
```

This is accepted with the requested sum/grouping/dataset. With no extra prompt text, an exact demonstration-state replacement produces `measure: sum amount amount` and `group_by: region`: `amount` is then a valid output alias in the third slot. Exact combined-state transfer produces `measure: sum amount` and `group_by: region`, omitting the optional alias. Both normalized calls match the request.

Thus exact wording is not the criterion. All learned candidates preserve parser/intent outcomes relative to frozen v19; the combined candidate also reorders valid lines in the other held-out question without changing its normalized call.

## Actual positive learning step

Every candidate starts from v19 and uses two positive state targets plus the identical eight original-reference replay observations. Replay is sampled once from a copy of the stored RNG state. Penalty is the existing 0.02; no held-out tuning or winner selection occurs. The decoder, input normalization, target mean and rank 8 remain fixed. Parameter storage is exactly 110,628 FP32 bytes for frozen and all candidates.

Positive targets retain separate cross-context provenance and both capture identities. The numerical solver minimizes geometric after-state error plus replay and proximal-prior terms; it does not optimize the probability of correct DSL tokens. The existing original-reference store remains unchanged. Candidates are separately versioned experimental artifacts, not automatic v20 publication or production activation.

Mean error to the positive after-state on two training pairs:

| Target condition | Before | After |
|---|---:|---:|
| Slot explanation | 0.274588652 | 0.273848047 |
| Positive demonstrations | 0.294351787 | 0.289566172 |
| Combined | 0.285577006 | 0.282702162 |

Replay MSE on the eight fitting references stays approximately 0.0370501 for all candidates. It is a fitting regularizer, not independent retention evidence. Lower state error here does not fix the visible syntax failure. No specific cause (basis, encoder, sample count, replay or objective) is established by this result alone.

## Evidence boundary and next checkpoint

The examples help reference behavior in these familiar inputs. No negative teaching examples are required for that observation. Full-state transfer shows a bounded causal effect at this FFN boundary; it is not a learned representation, an input-independent memory or proof of a generally understood contract. There is no length-matched irrelevant-text control to isolate why the additional context helps.

The current small, fixed-basis state-MSE update does not retain the observed correction. The next controlled diagnosis should compare transferred states, representable approximations and learned predictions to locate where this chosen approximation loses the effect. A closest geometric projection alone cannot prove that no functionally useful point exists in the same latent span. Broader independent contexts and a direct functional objective remain open; do not simply add more explanations, increase capacity or blame replay without evidence.

## Validation

All twelve disabled/observed conditional captures match exactly. Conditional and ordinary-prefix original/identity replay controls match cached logits and responses exactly. The learned evaluation reproduces frozen v19 response tokens and endpoint metrics exactly. All 44 guidance/transfer responses and 24 learned-evaluation responses reach EOG within the cap. Original weights and the complete v19 store remain unchanged.

The Python CTest passes 103 tests; type checks pass. No native source change or native rebuild was required. Two actual GPU studies complete: guidance/capture/transfer takes 608.46 seconds, and candidate fit/evaluation 127.37 seconds. Individual fits/publication take about 0.07–0.08 seconds. These timings include controls and serialization, not production throughput or speedup evidence.
