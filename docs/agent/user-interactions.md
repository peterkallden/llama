# Shared user interactions and operation approval

This page documents implementation and ownership, not a promise that every
planned producer/UI is already available. See the [implementation plan](interaction-surface-implementation-plan.md)
and [verification record](validation/user-interactions/README.md).

## Implementation status

| Area | Status |
| --- | --- |
| Shared durable operation store and MCP compatibility facade | Implemented and contract-tested |
| Shared dispatcher assignment suspension/resume owner | Implemented and contract-tested |
| Existing external MCP forms, Tasks and MRTR | Existing behavior preserved in selected regression tests |
| Native model questions and methodology | Implemented and contract-tested for saved-plan steps |
| Pre-plan route clarification checkpoint | Implemented and tested through the runtime driver |
| Research-phase clarification checkpoint | Pending implementation |
| Per-operation policy approval | Pending implementation |
| Web composer panel and reply endpoints | Pending implementation |
| Shared first-party MCP App | Pending implementation |

## Host ownership and transport seams

`tools/agent/runtime/agent-operation-store.*` is the existing durable Task lane
with transport-neutral types. It uses the same `common_agent_data_store` task
records and schema; it does not add a question database or execution worker.
`agent-mcp-task.*` retains compatible source names and MCP wire rendering.
The host caller ceiling is declared in `host/agent-caller-policy.h` and projected
through the existing MCP caller-policy alias.

`agent-assignment-operation.*` owns one admitted command and dispatcher handle
across input waits. It creates no scheduler. Its production driver submits to
the existing daemon dispatcher. Tests can inject the same narrow submission and
cancellation callbacks without starting a model or worker.

```text
protocol/user entry -> validated command and authenticated caller ceiling
                   -> existing operation-store admission/persistence
                   -> shared assignment owner -> existing dispatcher
                   -> runtime saved-plan suspension -> pending interaction
                   -> durable accepted input -> same assignment resume
                   -> normal completion/cancellation
```

The MCP daemon adapter prepares and renders protocol-specific requests/results.
The assignment owner handles provider lifetime, saved research workspace,
remaining compute deadline, authority narrowing and cooperative cancellation.
No adapter should maintain its own alternate job state or restart a task after
an answer.

## Continuation and authority invariants

An assignment is admitted at most once. A waiting assignment resumes only when
its shared interaction state has accepted input and a continuation checkpoint.
The caller/audience/namespace/project and tool catalogue/profile must still
match. Write authority is the intersection of the originally admitted command,
the original caller ceiling and the current caller ceiling. In particular,
`optional<bool>` write flags are checked by value, not by whether they are set.
A duplicate resume cannot schedule another slice. Cancellation is idempotent.

The operation owner persists input before applying it or asking the assignment
owner to resume. Human wait releases dispatcher/inference capacity and preserves
the remaining compute deadline. Total operation TTL remains a separate bound;
it is not extended by an answer or reconnect. Existing saved-plan budget and
receipt validation remains in the runtime and session host.

Saved-plan checkpoints retain exact plan/turn/version identity. A separate
route-selection checkpoint retains the composed prompt, question identity and
remaining budget without creating a plan. Arbitrary research-phase yields are
not yet resumable native questions. A pending question
without a continuation checkpoint is rejected instead of exposing an unusable
form. Daemon restart interrupts resident work without replay; a durable record
is not an executable restart checkpoint.

## Questions versus approvals

Ordinary form acceptance currently grants no tool, filesystem or project access.
A native model question and a host policy approval are separate planned origins
using the same interaction state and presentation contract. `requires_confirmation`
metadata is not an implemented per-operation user-approval mechanism. Until the
approval stage is delivered, existing host/profile gates retain their behavior.

Future native/model fields must never select host identities, review authority
or arbitrary executors. Approval must bind a concrete host-prepared operation
and its revisions, and be validated at the side-effecting boundary. The planned
web/App presentation must not become an alternative permission path.

## Native question contract

`interaction.request` accepts `kind` (`clarification` or `decision`), `title`,
`message`, a flat form `schema`, optional `reason` and optional `recommended`
field values. The host chooses the assignment/step identity. Recommendations
must satisfy their field constraints and are not submitted automatically.
The model cannot choose an approval origin, operation key or executable action.

The native tool provider exposes this tool only for an interaction-capable
assignment, and executes it synchronously so the runtime can save its pending
step. Direct registry execution reports unavailable instead of creating an
unresumable form. The shared helper records a host-owned `native_question`
origin and rejects changed content under an existing question identity.

A pending question yields the step without marking it complete or producing a
final answer. After durable acceptance, the same step receives an `answered`
result containing the user's action and structured content. Decline and cancel
remain explicit actions. Reading that answer completes the already charged
question call; it does not replenish or consume another tool-call allowance.
Other tool calls, including existing remote exchanges, retain their accounting.

The starter method library includes `user-clarification-v1`. Importing that
library remains an explicit existing deployment action; editing its source does
not change an installed daemon's method definitions.

## Clarification before route selection

Input-capable assignments can select a typed clarification outcome from the
existing route selector. This uses the same native question materializer and
operation store; it is not a fake plan step or a second planning engine.
Only the first pre-plan clarification is offered by this stage. Later saved-plan
questions use `interaction.request` and its normal per-assignment bounds.

The host records a `route_selection` continuation with the original composed
prompt, turn identity, question key and existing execution/tool/revision/step
ceilings. Input wait returns before family selection, synthesis, reflection or
learning. On resume the accepted response is appended to the retained prompt
and the unfinished route selection continues. Decline/cancel is explicit data,
not approval or permission. Current caller authority is still rechecked by the
shared assignment owner. Clients without input support retain the earlier route
selection behavior.
