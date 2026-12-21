# Existing workflow evidence connected to ALC — 2026-12-21

## Outcome

The normal runtime driver now supplies each saved successful slice, before
workflow return/handoff, to the existing
request-owned live producer. The producer joins its exact prepared compact-DSL
generation and actual execution result with the already persisted workflow result
requirement and host verification records. The supported `statistics.describe.v1`
path no longer needs a manually registered `learning_contract_provider`.

The analysis is documented in [the evidence-path analysis](../live-evidence-analysis.md).
There is no new learner, evidence store, semantic router or numerical training
objective. Existing capture/collection permissions and family policies still apply.

## What the tests establish

| Controlled condition | Result |
| --- | --- |
| Completed matching step; independent requirement; passing before/after checks; complete matching output | One positive source |
| Missing required host check | No positive source |
| Failed host check | No positive source |
| Result missing requested mean | No positive source |
| Another turn | No positive source |
| Ambiguous repeated identical invocations | No positive source |
| Repeated finalization | No duplicate source |
| Frozen candidate adds a different scan limit | Rejected: original result evidence does not apply |
| Frozen candidate omits rather than explicitly emits empty grouping | Accepted under the existing requirement check |

The initial native fixture failed because it supplied explicit empty grouping to
the execution observer while the rendered DSL omitted that optional empty array.
The fixture now executes the shared parser's actual call. Production exact-call
matching was retained.

## Fresh model qualification

A controlled native producer fixture recorded a request for count and mean of
`amount` on `dataset://orders`, without grouping. Its simulated tool result
contained count 3 and mean 13.333333333333334; the existing host result verifier
checked the requested cells. This is explicitly controlled experimental material,
not a naturally observed production example or a live external dataset execution.

The exact recorded model-facing context and saved requirement then went through
fresh frozen-reference capture, native continuation, shared workflow verification
and ALC qualification using Qwen2.5-1.5B-Instruct-Q4_K_M. The final binaries were rechecked after locating the slice callback before
workflow return/handoff. This is a repeated check of the same controlled case,
not an additional independent context. The generated tool call was:

```text
open! statistics.describe
dataset: dataset://orders
columns: amount
```

The response parsed, ended at EOG and passed the saved requirement plus matching
original-execution options. Qualification returned `approved` with
`positive_behavior_verified`. Observed and disabled reference logits were exactly
equal. Execution used f16 KV storage, automatic GPU fitting and 23 effective GPU
layers on CUDA0. The recorded FFN boundary is layer 14, width 1536.

The native replay checks the newly generated decision; it does not rerun external
data tools or prove a subsequent natural-language answer. The requirement itself
remains a separate model task interpretation. These scopes are explicit on the
source, not silently elevated to arbitrary user-goal correctness.

## Checks and limits

- 328 distinct Python tests verified: 320 passed in discovery; the 8 tests needing
  explicit native-worker registration were then run separately and all passed.
- All 10 selected CTests passed, including workflow grounding, runtime routing,
  daemon seams, learning worker and six ALC checks.
- Python type checks and `git diff --check` passed.
- Affected native targets, CLI, daemon and MCP server rebuilt successfully.
- One fresh controlled Qwen GPU qualification passed through the actual native
  oracle and ALC source decision path.

The qualification still reports `training_ready=false` and
`production_eligible=false`; study partitioning and typed target materialization
remain required. No training was run, original weights were unchanged, and no
running daemon was restarted or experimental inference activated. The model check
is one controlled integration case, not evidence of general learning improvement.

SemiOracle forced contexts, raw layer-only captures and incomplete historical
records keep their existing separate adapter/admission boundaries. Other domains
need an existing supported result profile or an explicitly grounded host verifier.
