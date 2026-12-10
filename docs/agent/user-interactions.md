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
| Initial/post-workflow research acquisition checkpoint | Implemented and contract-tested |
| Post-reflection interaction checkpoint | Implemented and contract-tested for resident assignments; live acceptance pending |
| Per-operation policy approval | Implemented and contract-tested for native patch/build/test; live acceptance pending |
| Web composer question panel, scoped replies and reattachment | Implemented and model-free tested; live model/browser acceptance pending |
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
remaining budget without creating a plan. Research acquisition retains a specific active task in the saved workspace.
Source-provided research forms remain unsupported and fail explicitly instead of
presenting an unresumable form. Native input after an authorized reflection
escalation retains its effective mode, review counters, draft/evidence binding,
guidance and research acquisition identity. A pending question
without a continuation checkpoint is rejected instead of exposing an unusable
form. Daemon restart interrupts resident work without replay; a durable record
is not an executable restart checkpoint.

For the Vite development proxy, preserve the browser-facing Host header so
Origin and Host refer to the same front door. The example proxy does this by
default. A different reverse-proxy setup must either preserve that relationship
or configure the web adapter's exact `--allowed-origin`. Do not bypass the
first-party JSON checks to accommodate a proxy.

## Resident runtime checkpoint

`common/agent/interaction-runtime.*` owns the host-only continuation values used
across slices. The generic interaction state holds a typed, immutable pointer;
no runtime callbacks, owner pointers or executable handles are serialized in it.
A restored frame must match namespace, project, session, turn and saved plan.
The host still validates the current plan version and execution envelope.
Remaining execution/tool/revision/step budgets are intersected, not replenished
by an answer. An already authorized escalation can retain its original bounded
extra execution allowance; the answer does not authorize another escalation.

The frame retains the effective deliberation/cognitive policy, consumed review
counts, unresolved checklist, last draft and its evidence fingerprint, guidance,
executed step IDs and research synthesis values. Research owns native question
identities per acquisition task rather than inheriting the last outer plan step.
A second acquisition pause before the plan loop is reconstructed retains the
same frame and remaining budget. A declined acquisition may finish with an
explicit bounded failure; continuation is not quality approval.

No adaptation observer is invoked while input remains outstanding, even if an
earlier step produced learning signals. A terminal assignment releases resident
checkpoint values. Daemon restart interrupts the task rather than reconstructing
or replaying this in-memory frame.

## Questions versus approvals

Ordinary form acceptance grants no tool, filesystem or project access. Native
questions and host operation approvals use the same durable interaction lane,
but only the authenticated first-party review endpoint can approve an operation.
MCP clients and Apps cannot acquire approval authority by submitting a form.

Profiles may opt into concrete review without changing the existing capability
ceiling:

```json
{"tools":{"profiles":{"development":{"operation_reviews":{
  "workspace.patch":"ask", "development.build":"ask", "development.test":"deny"
}}}}}
```

Supported modes are `allow`, `ask`, and `deny`; absence preserves existing
behavior (`allow` for an unspecified operation). Interactive deployments should
set these entries explicitly. The local web test profile asks for workspace
patches and allows build/test inside its configured Podman sandbox; other profiles
retain their existing defaults. Tools with explicit `deny` are omitted from the
model's active tool view, while direct adapter calls still enforce the denial.
Hidden tools, read-only callers and unavailable runtimes remain denied.
Source rebinding retains the stricter parent review policy and cancellation gate.
An explicit authenticated read-only write ceiling also narrows the daemon's
per-call profile before resolution. A profile default cannot overwrite it, and
an authenticated write ceiling cannot grant operations excluded by the profile.
The configured profile is not mutated for subsequent callers.

A changed policy/configuration cannot silently reuse a pending approval.

`workspace.patch` presents the complete before/after text and binds root/source,
arguments and content hashes. Review material is bounded to 24 KiB; oversized
proposals fail explicitly rather than hiding part of the change. The existing
workspace preflight runs again after the answer. Changed input cannot reuse the
approval, and the immutable change receipt records its fingerprint and authority.

Build/test review binds the resolved target, configuration/filter, immutable
source snapshot, command, runtime and enforcement policy. Initial reviewed runs
require exactly one code-source snapshot; additional input resources are not yet
supported for `ask`. Snapshot validation precedes the question; materialization
and runtime execution follow approval. Unsupported isolation fails before asking.

A grant is claimed once and committed immediately before dispatch, subject to
current cancellation/deadline checks. Repeating an accepted HTTP review can
acknowledge the same answer but cannot schedule another execution. Restart never
replays an approved side effect. Native web review displays the concrete patch
or command above the composer; the shared component defaults to read-only review
when hosted on another surface.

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
learning. On resume the retained prompt is restored and accepted native input is projected
at the shared generation boundaries before the unfinished route selection continues. Decline/cancel is explicit data,
not approval or permission. Current caller authority is still rechecked by the
shared assignment owner. Clients without input support retain the earlier route
selection behavior.

## Research acquisition checkpoint

`interaction-research.*` reserves the outer plan using host-authored
`host_input_wait` observations and releases that reservation with
`host_input_resolved`. Model-authored plan operations cannot write either source.
The reservation also works when the workflow's tool steps are already complete.

A native clarification yields before the current source task advances. The
checkpoint retains its exact task ID, workspace, plan version and remaining
budgets. The runner resumes that active task instead of calling its normal
new-task scheduler. No source-call or completed-iteration charge is spent merely
waiting for a native answer; selection-generation tokens remain accounted for.

The workspace factory distinguishes the same input-bound execution from a new
execution using the host checkpoint. Input resume retains the old inventory,
task states, budget ceilings and no-progress counter; it must not import input
sources again. A new execution retains the prior behavior of adding only its
newly authorized budget. `execution_elapsed_ms` persists compute time across
input waits, excludes the human wait and defaults to zero in older snapshots.
The existing method allowance is shared between execution and checkpoints;
already-used review counters cannot decrease across an input pause.

Identical answered questions are not requested again. A distinct follow-up gets
a host-owned question identity and remains within the same assignment's bounded
interaction count and accumulated research/compute budgets.

Post-reflection native input retains the resident review/draft continuation
described below. Source-provided research forms have no replayable provider-call
checkpoint; they fail explicitly. Existing external MCP forms in saved tool
steps retain their previous support. Source-provided research forms are not
advertised as a working interactive path.

## Accepted input in model context

`common_agent_interaction_state::native_answers()` is a read projection of the
existing assignment state, not another context or memory store. The shared
runtime generation helpers and the chat/family generation boundaries use that
projection. Planning, research assessment/comparison and response generation can
therefore see accepted user decisions without separate per-phase prompt copies.
The projection retains complete answers and remains subject to ordinary
generation-budget admission.

Only answered `native_question` entries are included. External provider forms
and policy approval entries are excluded, even if they use the same presentation
metadata or request keys. Native decline/cancel records contain only their action;
unsubmitted field contents are not passed to the model. Accepted answers remain
user context and never grant tool, filesystem or project authority.

## Form response identity

Native form request IDs are opaque and derived from the host operation key.
Clients must echo the supplied ID; they must not assume a fixed `native` key.
Different question steps/follow-ups get different IDs, while replay of the same
pending step preserves its ID. A late answer from an earlier question is ignored
rather than applied to a later form, even when both forms have the same schema.
This follows the existing operation-bound projection used for remote MCP input.

## Transport-owned caller metadata

Daemon tool commands carry an optional C++ `authenticated_caller` value. The
transport attaches it after parsing; JSON cannot provide it. TCP/Unix use their
existing authenticated policy, HTTP uses its MCP policy, and trusted local
stdio uses its local scope and configured write ceiling. A custom stream
preparer without a caller binder does not receive a trusted-local identity.

The binder checks namespace/project, narrows writes by value, fixes the caller
profile and enforces the tool allowlist. App calls are checked against the owner
tool and still pass the existing resource/visibility checks for child calls.
Native private controls retain their own authorization; their reserved names
are not entries in the model's tool catalogue. Project source writes require a
true write value, not merely a populated optional flag.

## Native assignment control service

`agent-host-operation-service.*` projects native submission/read/reply/cancel over
that same operation store. `agent-assignment-observer.*` shares dispatcher
observation between native control and MCP; only result rendering differs.
The daemon creates one durable store when its data backend supports task rows,
even without inbound MCP HTTP, and HTTP Tasks reuse that instance.

The private `_host.interactions` adapter accepts only transport-bound caller
metadata and rejects App calls. Reads/replies/cancellation require the original
caller, audience, namespace, project and session. A session binding is stored
additively in the existing task schema; older rows have no native session
binding. Original MCP projections retain their existing visibility rules.

Admission retries with the same request ID and fingerprint return the existing
record while retained; changed input cannot reuse it. Native transport
submissions carry a creation timestamp and expire after five minutes, before
the one-hour operation TTL. Clients must inspect a known task after a lost
response, not blindly create new work. Replies do not renew the Task TTL.

Native assignments currently require a fixed caller profile to match the host
assignment profile. Explicit tool ceilings are carried into the turn. Changing
the host configuration during input wait fails resume without replay, including
pre-plan waits that have no saved plan envelope yet. This conservative boundary
does not implement per-turn profile switching.

Shutdown cancels resident operations and releases the shared store before the
dispatcher/data backend are destroyed. Startup recovery still interrupts rather
than replays resident work. Private control is not a new model/workflow-start
capability, and ordinary answers remain distinct from policy approval.


## Web question surface

Interactive `POST /api/v1/turns` submits once through the private host adapter.
The response contains the admitted task identity; ordinary legacy requests keep
the synchronous response contract. The current task ID is recorded in existing
chat metadata, not a second job store. The browser polls the shared record and
shows `InteractionPanel.vue` above the composer while input is required.

`POST /api/v1/chats/{session}/interactions` supports `get`, `respond` and `cancel`.
It authenticates the web request, validates chat/project membership and forwards
the session-bound control to the daemon. Response mutations require a same-site
JSON request. The daemon independently enforces the transport principal and
Task/session scope. The endpoint cannot submit arbitrary private commands.

Forms support flat strings/enums, booleans, numbers/integers and arrays of string
enums. Recommendations may prefill fields but never submit them. Plain-text
rendering escapes question metadata. Unsupported forms show an explicit
limitation. Decline sends no field contents. Cancel addresses the admitted task,
including when its dispatcher slice has already yielded.

Ordinary replies continue the original assignment without adding a user turn.
Polling with the same interaction revision preserves edited field values.
Reload/chat selection reattaches to the task from chat metadata without
reconstructing/resubmitting the command. Detaching polling does not cancel host
work. A lost connection retains the known active assignment so it remains
cancellable and blocks accidental parallel submission. Reconnection uses reads
rather than execution retries. Daemon restart still reports interrupted work.

The ordinary form surface renders questions and cannot approve operations.
Native web operation review uses the separate trusted response adapter described
below. The optional shared MCP App remains pending. Deterministic web/host tests
do not imply live Luna/browser acceptance.

## Typed approval-response authority

Interaction validation/apply and durable Task update take a host-only typed
reply authority. The compatible default is `client`. A `policy_approval`
interaction rejects that default, even if response JSON claims to be a trusted
review. The store additionally requires the current caller's write ceiling,
persists the accepted authority before resume and resets it for a new question.
Accepted host-form content excludes user-supplied authority metadata. Approval
responses are excluded from the native decision projection sent to the model.

This gate does not yet create a prepared operation, claim a grant or expose a
trusted approval route. Native question replies and standard MCP Tasks/update
still use the ordinary client authority and cannot approve operations.

### Control responsiveness

Native `_host.interactions` calls use the dispatcher's synchronous control path,
through the same service and caller-bound executor as queued tool calls. They do
not wait behind the assignment worker whose progress they inspect or resume.
Ordinary tools remain queued. This scheduling distinction grants no additional
project, tool or approval authority. Dispatcher locks are released before control
execution, since accepting input can enqueue continuation work.

### Multi-phase method tool lifetime

A standalone blueprint with phase review keeps the host-authorized tool catalog
for the lifetime of its retained planner. An orientation-time family choice is
not a later implementation/verification capability ceiling. Each concrete slice
selects its operations from that catalog; execution-envelope phase rules,
project-source scope and prepared-operation review are still enforced at dispatch.
Ordinary single-plan family routing retains its existing filtering behavior.

Native `workspace.patch` is classified as a policy-gated `artifact_write`.
It does not require the container backend used by `development.build` and
`development.test`. The classification changes availability, not authority:
the profile must permit writes, the caller/source ceilings still apply, and an
`ask` review still requires a trusted one-use approval before file publication.

Model aliases keep their short parser limits. After aliases are rebound to
host-issued durable method-step identities, argument materialization checks the
exact completed source step and its retained observation instead of applying
the alias length limit again. JSON pointer and total argument budgets remain.

The native model-facing tool description projects the effective `ask` policy:
a concrete invocation prepares the operation and requests host review before
publication/execution. This is informational; only the trusted reply adapter
can grant approval. The `workspace.patch` schema also exposes the existing
operation types, one-based inclusive line fields and text content, rather than
requiring the model to infer an undocumented object format.

`plan.get` remains registered when its host plan store and plan-ID binding are
configured, including before the first plan. An empty binding returns an
unavailable result. Creating the plan must not add a tool to a paused route and
invalidate its execution-envelope identity on resume.


## Planner and source context after a reply

General model-facing plan goals allow 512 characters through the shared
`common_plan_model_goal_max_chars` bound (JSON, compact DSL and normal planner).
The single host-bound-tool optimization retains its 96-character bound.
Bindings require explicit dollar syntax; a literal filename such as
`settings.txt` does not become a reference because `settings` is a step alias.

`project.sources.list` exposes its actual paged result contract. The default
source is `default_source`; individual identifiers are `sources[index].source_id`.
Inventory and paging evidence survive the existing compact model projection,
including nullable offsets. These descriptions do not grant source authority.
Workspace, project and development families describe their registered abilities
so family selection can use capability evidence without hard-coded task routing.

The native question tool has the local-read classification matching its
read-only registration. It is exposed only when the assignment supplies an
interaction state. Answers are user decisions, not operation approvals. The
continuation projection explicitly says to apply accepted answers and continue
the pending task without asking the same question again.

The production daemon/web transport contract can be tested without a model via
`test-agent-web-review-chain`. It covers structured answers, the prepared patch,
trusted approval, readback and negative/restart paths. A scripted HTTP model is
used only to make the transport test deterministic; live model acceptance is
reported separately in the [follow-up report](validation/user-interactions/followup-2026-12-04.md).


When a compact intermediate method review closes all remaining phases, the
runtime advances to actual answer generation and a separate final review.
Accepting phase work never publishes the internal work-review placeholder as a
user-facing response. Mandatory execution, unresolved blockers and existing
iteration budgets still apply. The native browser chain and its live Luna
acceptance are documented in the [finalization report](validation/user-interactions/luna-finalization-2026-12-05.md).


## Retained phase decisions and connected plans

A validated phase decision persists in the existing `method_phase_review`
observation with its reason and evidence references. Reviewers may omit
unchanged verdicts; omission retains their previous values. Reopening a
prerequisite invalidates dependent completion through the existing method
review contract. Review instructions now explicitly require reuse of closed
phase results and allow one review to close multiple phases.

The selected ready phase identifies the entry point of a bounded plan. It does
not require the planner to stop at that phase boundary. Initial and continuation
planners may include connected inspection, change and verification operations,
using existing result bindings for values produced by earlier steps. A trusted
operation-review pause resumes the same saved plan. It grants no new tool or
source authority and does not by itself require another planner invocation.
Execution dependencies, hash checks and failure recovery remain enforced.

The method-phase contract and development-method functional smoke cover a
single connected plan with a dependent result binding and no second planner
call. The daemon/web review-chain test covers the actual question, approval,
patch and readback transport. These are deterministic mechanism checks; fewer
Luna generation calls still require a fresh measured model run. Raw evidence
projection and review frequency are not changed by this step.


## Host gates and model outcome review

Successful host-recorded tool execution establishes that the host's required
permission, approval and dispatch-order gates were satisfied for that concrete
operation. Later reflection assesses output correctness and requested
verification. It must not reconstruct host authorization from file contents,
require a separate approval proof after successful execution, or replay a
successful side effect to recreate that proof. Explicit host failures retain
their normal repair and bounded-stop behavior. Approval metadata remains an
audit record, not another model approval decision.

The real reflection-generation test checks this responsibility boundary in the
prompt reaching inference. The daemon/web chain retains negative approval,
changed-input and duplicate-dispatch tests; no host gate is bypassed.


`workspace.patch` also accepts a bounded `changes` group. One review binds all
file before/after images; the same preflight is rerun on resume. Group journals,
conditional rollback and partial outcomes are described in
[Workspace change groups](workspace-change-groups.md). The existing single-file format
remains supported.
