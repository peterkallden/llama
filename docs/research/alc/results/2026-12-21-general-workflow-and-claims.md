# General workflow and source-claim automation — 2026-12-21

## Implemented

The existing live ALC source path now supports all seven existing workflow check
operations and accepted source-bound compact-DSL drafts. Both reuse the same
publisher, resource type, importer, positive qualifier and learner. Original
weights and numerical learning primitives are unchanged.

The [design and evidence boundaries](../general-workflow-and-grounded-claims.md)
describe source resolution, exact host-proof matching, bounded snapshots, accepted
draft binding and preserved UNKNOWN results. New views of one original task share
task/family identity and therefore cannot inflate independent-case readiness or
cross train/evaluation partitions. Existing study-input deduplication remains.

The ordinary workflow verifier's records remain identical with capture disabled.
Seven positive/negative operation replay tests exercise required, equal, member,
count, status, dimension membership and coverage. A scoped dataset dependency is
also snapshotted: replay uses the recorded rows, while a changed URI is UNKNOWN.

Accepted-answer collection runs through the actual CLI draft executor seam. It
requires the accepted response text, latest matching host claim proof, immutable
source handles and required before-answer checks. Incorrect values, missing facts,
missing proof and unrelated accepted text cannot publish a positive source.

## Native verifier probes

These are controlled verifier probes, not model-generated answers or training data.

| Probe | Known | Passed | Meaning |
| --- | --- | --- | --- |
| Original workflow invocation | Yes | Yes | Declared conditions established |
| Wrong bound dataset | Yes | No | Required equality violated |
| Different scan option, no matching result | No | No | Original result evidence does not apply |
| Original declared facts | Yes | Yes | Claims match source positions and coverage |
| Different wording, same declared facts | Yes | Yes | Prose equality is not required |
| Unsupported declared value | No | No | Shared claim verifier cannot establish it |
| Dropped preserved fact | Yes | No | Explicit fact coverage not satisfied |

Free prose is outside the semantic claim contract. A passing claim receipt must
not be described as proof that an entire natural-language answer is correct.

## Fresh frozen-model checks

The native source-publication fixture uses controlled inference/tool receipts,
explicit controlled provenance and host checks. Its two new views were then
qualified using actual Qwen2.5-1.5B-Instruct-Q4_K_M GPU execution, f16 KV storage,
FFN boundary 14, width 1536, automatic fitting and 23 effective GPU layers.
These are two views of **one controlled task**, not two independent natural tasks.

The fixed workflow probe requested `statistics.describe` on `dataset://orders`,
column `amount`, without grouping. Its registered conditions check the dataset
binding and one-column result. The actual generated invocation was:

```text
open! statistics.describe
dataset: dataset://orders
columns: amount
```

Qualification: **approved**, reason `positive_behavior_verified`.
This establishes the registered conditions, not every aspect of the user goal.

The grounded draft requested count 3 and mean 13.333333333333334 through source
handles E1 and E2. The actual frozen-reference response was:

```text
answer: null
claim: E1
value: 3
claim: E2
value: 13.333333333333334
claim: E1
value: 3
claim: E2
value: 13.333333333333334
claim: E1
value: 3
claim: E2
value: 13.333333333333334
claim: E1
value: 3
claim: E
```

Qualification: **pending**, reason `reference_completion_incomplete`.
It reached the fixed 128-token completion budget without EOG and repeated claims.
The case and budget were not retuned. No positive learning target is admitted from
that incomplete reference response. Values in the source handles can also be
constrained by output grammar; repeating them is not proof of newly learned knowledge.

Both views retain exact observed/disabled reference logits and identity token
replay. No compression candidate was trained or evaluated in this change.

## Grammar replay correction

Native functional completion previously ignored a recorded grammar. It now applies
the established llama grammar sampler before greedy selection and resets grammar
state per completion/arm. Qualification requires the emitted grammar-applied flag
for grammar-bearing contexts. Tests cover refusal of receipts missing that flag.
This remains a fresh deterministic reference run, not restoration of the original
production sampling state or KV history.

Grammar-bearing completion results cannot be interpreted as learning gains over
older unconstrained runs. Current source, binary/library and input bindings prevent
incompatible cache reuse. Raw logit metrics/reference-forced trajectories retain
their previous definitions. Grammar-free completion remains greedy.

## Validation and status

- 330 Python tests passed with no skips, including actual native publication,
  import, shared oracle and worker integration.
- All 10 selected CTests passed.
- Python type checks and `git diff --check` passed.
- CLI, daemon, worker, MCP server and affected native targets rebuilt successfully.
- Real frozen GPU qualification approved the workflow view and correctly retained
  the incomplete source-claim view as pending. The same fixed cases were rechecked
  after the final UNKNOWN-classification correction; these are repeated checks,
  not extra independent observations.

The numerical core remains task-independent. No new training on these examples,
production activation, daemon restart or original-weight update occurred. Qualified
source data still needs the existing study partitions, typed targets, independent
coverage and retention checks. SemiOracle forced contexts and other incomplete
source types remain on their separate adapter paths.
