# Shared user interaction and operation approval

Status: implementation in progress. Host foundation and saved-plan native questions are implemented and verified; pre-plan route continuation is implemented and verified through the runtime driver. Initial/post-workflow research input and native answer projection are implemented and contract-tested. Native scoped assignment control and the web composer question panel/reconnect path are implemented and model-free tested. Post-reflection input, concrete approvals, MCP App projection and live model/browser acceptance remain pending. Baseline inspected at
`97b686e1e2` on 2026-12-03. Current delivery status and verified boundaries are tracked in [user interactions](user-interactions.md). Related deferred work: [development lifecycle backlog](development-lifecycle-backlog.md).

## Objective and ownership

Let the agent ask structured clarification/decision questions and let the host
request approval for concrete operations. Present both next to the web composer
and through optional MCP Apps, backed by one host interaction/continuation path.
Keep methodology, model interpretation, execution policy and presentation separate.
No second workflow engine, executor, approval database or question store.

The model chooses when information matters and proposes question content and
alternatives. A shared procedure explains this behavior. The host owns scope,
identities, schema validation, policy classification, pending state, durable
responses, continuation and operation authorization. A frontend renders bounded
host data, never model-generated HTML. A form acceptance is not an execution grant.

## Observed implementation and gaps

- `common/agent/interaction.*` already validates bounded flat forms, scopes
  exchanges, supports partial/duplicate responses and retains continuation and
  provider lifetimes. Its continuation currently requires a saved plan identity
  and version. The current schema limits and external-form compatibility remain.
- `common/agent/agent-runtime.cpp` suspends saved-plan execution after a tool
  yields input, retains the pending step and remaining budgets, and avoids final
  reflection/learning. The first production producer is the outgoing MCP peer.
- `tools/agent/daemon/agent-daemon-mcp-agent-tools.cpp` currently owns important
  assignment resume/deadline logic inside a protocol adapter.
- `agent_mcp_task_store` already persists accepted replies before resume and
  uses the existing common data store. Its record/owner types are MCP-shaped.
  Daemon restart interrupts resident work; it does not restore executable jobs.
- Native clarification in `agent-planning-selection.cpp` currently returns text.
  Unsupported pre-plan/research yields fail rather than offering an unresumable
  question. Merely adding an interaction tool does not fix those boundaries.
- Policy flags and `requires_confirmation` govern exposure/execution; they do
  not by themselves create a human approval request or a per-operation grant.
- `/api/v1/turns` follows the ordinary daemon command path and removes its active
  web-turn entry after the response. `session.ts` handles terminal events but
  has no complete pending-question/response/resume route. A new component alone
  would leave the task lifecycle incomplete.
- `App.vue` contains the composer. `McpAppHost.vue` already binds app resources,
  provider/tool visibility and sandboxed messaging. Existing document and
  investigation Apps provide build/embedding patterns. Their write permission
  must not be interpreted as permission to approve arbitrary operations.

These observations were checked through source reads and semantic reference
queries, supplemented by source search because index coverage remains unknown.

## Target flow

```text
Blueprint + shared interaction procedure
          |
          +-- native model question / decision -----------+
          |                                              |
          +-- concrete proposed operation -> host policy -+
                                  allow / ask / deny      |
                                                         v
                            Existing shared host operation + interaction state
                                       |              |
                              native web panel     MCP form / optional App
                                       |              |
                                       +------ reply --+
                                                |
                       validate owner, revision, content and current policy
                                                |
                        persist response -> resume the same assignment
```

Allow/ask/deny is a proposed typed policy outcome, not a claim that the current
boolean policy API already supplies all three states. Existing authorization
remains the ceiling. Ordinary previously authorized actions remain allowed;
only configured, reviewable cases enter ask. A hard-denied/hidden capability
cannot be enabled by asking an ordinary question.

## Shared contracts

Extend existing interaction records/projections rather than persisting a second
form copy. Separate host-owned fields from model/external content:

- Identity: assignment/operation, interaction, revision, namespace/project/session
  and turn; opaque transport handles are host-issued.
- Host-owned origin: native question, external provider form or policy approval.
  Only policy evaluation can create an approval kind. Model/tool text cannot
  self-classify as authorization.
- Presentation: title, message, why input is needed, bounded fields/options,
  stable option IDs, consequences and optional recommendation/reason. Ordinary
  questions can offer a free-text alternative. Defaults are not submitted answers.
- Answer: interaction identity, expected revision, idempotency identifier and
  accepted/declined/cancelled form content. Whole-assignment cancellation stays
  distinct. Protocol adapters translate to current accept/decline/cancel forms.
- Approval binding: host-generated operation fingerprint, reviewed arguments,
  relevant source/content revisions and policy identity, together with the
  authenticated review authority and receipt. Not a model-supplied boolean.

Keep the current flat form subset; start with single choice, bounded multi-choice,
text, number and boolean fields. Unsupported schemas fail explicitly. Do not
introduce arbitrary JavaScript, recursive form builders, file upload or secret
collection. Descriptions/links from models/providers remain untrusted data.

## Native model interface and methodology

Proposed `interaction.request` is a bounded model-facing operation for information
and decisions, not approval issuance. It takes content/schema/options, not host
identities, executor names, authorization flags or a workflow to start. The
runtime binds it to the active assignment and safe continuation point.

A small `user-interaction-v1` procedure belongs in the existing starter library.
Reuse it from development, investigation, deliberate and research methods. It
asks only for material missing input, prefers a few understandable alternatives,
explains the recommendation, offers another answer where appropriate and reuses
still-valid prior answers. It does not force a question after every phase or
route requests using hard-coded intent keywords. Update library version and
receipts through the normal import path; repository edits do not update a
running daemon's imported methods.

Before a saved plan exists, extend the current typed route/clarification output
to carry the same validated question proposal instead of only a message string.
The host materializes it against a pre-plan assignment checkpoint. Do not invoke
a fake tool step merely to obtain a plan ID. Saved-plan questions use the native
request tool; both producers enter the same interaction state.

For the optional App, proposed narrowly scoped `interaction.inspect` and
`interaction.respond` read/respond to an already issued interaction handle.
These are client/App-facing surfaces, not generic host administration. Ordinary
App response calls cannot mint approval. MCP clients retain Tasks/MRTR form
response paths; REST endpoints are adapters to the same service.

## Continuation and persistence

Extract assignment lifecycle ownership currently embedded in the daemon MCP
adapter into a protocol-neutral host module, for example
`tools/agent/runtime/agent-assignment-operation.*`. Reuse dispatcher submission,
existing durable Task/operation storage and the common interaction state behind
compatible MCP facades. Move wire rendering/caller-policy translation to the
adapters. Do not mirror records into a web-only store or add a scheduler.

Extend the existing checkpoint contract with explicit resumable stages:

1. Pre-plan clarification: retain assignment scope, original request, selected
   context/working result, pending question and remaining budget. Resume the
   unfinished planning stage with the answer; do not invent a completed plan step.
2. Saved-plan input: retain exact plan/turn/version, pending step, completed
   receipts and budgets. Resolve the native answer into that same step without
   creating another question or replaying completed side effects.
3. Research/method boundaries: retain the existing research workspace and phase
   context at a validated checkpoint. Resume that stage and feed the answer into
   the same outer plan. Arbitrary unsupported yields remain explicit errors.

Define native request creation, suspension and reply consumption accounting so
resume cannot refill budgets or charge question creation again as new model
work. Preserve existing remote exchange accounting and verify it with regressions.
Human wait does not hold inference/dispatcher capacity and does not consume the
remaining compute deadline. Retention expiry and cancellation remain bounded.
The existing Task TTL is a total lifetime measured from creation and can expire
active/input-waiting work; it is not paused by the compute-deadline adjustment.
Add an explicit host-configured human-input deadline and show its remaining time.
A proposed web default is 15 minutes within the admitted operation lifetime;
shorter caller TTLs and existing host limits still win. Set adequate lifetime at
admission through existing configuration, never silently extend it on each
question/reconnect. Keep legacy MCP lifetime defaults unchanged unless explicitly
configured. Test compute, input-wait and total-lifetime expiry independently.

Persist replies before applying/scheduling resume. Duplicate replies are
idempotent; stale/mismatched revisions fail. Browser refresh fetches the current
pending state while its owning operation remains live. Preserve current explicit
interruption after daemon restart: no automatic replay, no executable approval
recovery and no claim of exactly-once side effects across a crash. Retained
pending history must then render as interrupted, not as actionable consent.

## Approval policy integration

Introduce a typed policy decision at the existing pre-side-effect execution seam.
Retain current capability/profile/authentication checks. Only tools already
eligible under configured authority can be designated reviewable; neither a
form nor UI metadata widens allow-writes/project/admin rights.

Initial concrete adapters cover `workspace.patch`, `development.build/test` and
presentation of existing project-source proposals:

- Extract/reuse side-effect-free preparation for a guarded patch so the displayed
  diff and the executed patch share one validated representation. Preparation
  must not create files or apply the patch before approval.
- Resolve development profiles to the actual authorized operation/environment
  before generating its review summary. Do not ask approval of an abstract target
  and then execute a different program/configuration.
- Route source-registration approval to its existing first-party review API,
  preserving proposal ID, registry revision, origin and authority checks.
  Generic input acceptance never substitutes for source approval.

At dispatch, recheck current policy, proposal identity and source preconditions.
Material changes invalidate the pending approval and require refreshed review.
Consume/reserve the specific authorization atomically with dispatch admission;
duplicate submissions must not execute it twice. Existing declared retry policy
remains bounded; an approval is not an unlimited retry or session-wide write grant.
A crash with uncertain outcome remains interrupted for reconciliation.

Place the gate at the side-effecting adapter/preparation boundary, not solely
in planner selection or tool visibility. The low-level registry's execute method
validates arguments then invokes its handler; that handler must not become a
bypass. Carry review authority through host-owned execution context, not a
client-supplied argument. Apply the same rule to the sandbox execution adapter.

Audit every entry path, including native agent calls, direct tools/call, web tool
calls and App calls. They must use the same gate. A path lacking a supported
continuation returns an explicit review-required/unsupported result without
mutating anything; it must not expose a question that cannot resume. Remote
provider forms remain data for that provider and do not authorize local tools.

## Web presentation and endpoints

Proposed routes, bound to existing authenticated chat/turn scope:

- `GET /api/v1/chats/{session}/turns/{turn}/interaction`
- `POST /api/v1/chats/{session}/turns/{turn}/interaction/responses`

Handlers forward to the shared operation owner and validate project visibility,
caller authority, expected revision and first-party origin as appropriate.
IDs alone grant no access. Keep one canonical pending record; SSE events notify
clients to read current state instead of becoming the source of truth.

Add a reusable `InteractionForm.vue` plus a native `InteractionPanel.vue` above
the composer, using shared typed contracts/view-model logic. Update `session.ts`,
`agent-api.ts`, event types and chat queue behavior to distinguish working,
waiting-for-input and terminal outcomes. A suspended task is not a finished
assistant answer. Keep question/answer history and a persistent waiting status.

For ordinary input, offer explicit composer mode "Reply to this question" with
free text and a clearly separate new-message action. Never interpret chat "yes"
as a policy grant. Recommendations require explicit submission. Preserve drafts
on errors, label stale/answered cards, disable duplicate submission and support
keyboard/accessibility. Declining a proposal differs from cancelling the task.

Approval confirmation lives in trusted native host UI with the canonical
operation summary and expandable details. The iframe can display the proposal
or request review, but cannot confer authority through ordinary tools/call.
For external clients, use client-native elicitation under an explicitly trusted
caller/review policy. Without that authority, show the limitation; do not
advertise an App button that cannot safely approve.

## MCP App and transport projection

Add a first-party `ui://llama-agent/apps/interaction` bundle using existing
MCP App resource registration, CSP, tool/resource binding and build/embedding
patterns. Reuse the same form component/view model as native web; do not maintain
a second schema or validator. App reads and ordinary replies are bound to the
issued operation/interaction/revision and owner scope.

A pending interaction must be renderable before the question-producing tool has
completed. Native web uses the pending-state endpoint. Modern MCP retains its
form inputRequests and optional App metadata/opaque context. A client that only
opens Apps after completed tool results uses native form elicitation instead;
App support is an enhancement, not a prerequisite or a circular wait.

Do not invent a new MCP protocol/extension. Preserve Tasks/MRTR/subscription
projections and old client behavior. Clients without a supported interaction
surface receive an explicit limitation, never automatic acceptance. Static App
resources contain no sensitive state; every dynamic read/response is authorized.

## Implementation sweeps and checkpoints

1. **Host contracts and shared operation ownership.** Extend common interaction
   types/checkpoints; extract lifecycle logic from the MCP-specific adapter;
   reuse existing persistence and preserve old Task/protocol contracts. Verify
   scope, persistence-before-resume, capacity release, restart interruption,
   cancellation, stale/duplicate replies and budget invariants.
2. **Native questions and methodology.** Add request collection/result contracts,
   runtime binding, pre-plan and saved-plan/research continuation, tool catalogue
   exposure and the shared procedure. Verify native questions and external forms
   together; no final answer or learning while input remains outstanding.
3. **Policy approvals.** Add the preflight/policy/dispatch contract and concrete
   adapters above. Test all tool entry paths, pre-existing authorization,
   hard-denied operations, forged form approval, changed sources/proposals,
   revoked rights and single dispatch for duplicate replies.
4. **Web integration.** Add scoped read/reply adapters, state/events/history and
   the composer panel. Verify suspended/terminal queue behavior, ordinary answers,
   trusted approval, error recovery, session switching and reconnect.
5. **Optional MCP App and full verification.** Build the shared rendering bundle,
   bind its read/reply surfaces and preserve transport fallbacks. Run combined
   protocol, web and model-backed acceptance scenarios before packaging.

Each sweep updates documentation/results and gets a coherent local commit after
its checks. No push, production restart or replacement of `~/agent` is implied
by this plan. Keep deferred project scaffolding/migration tools out of scope.

## Verification and acceptance

Extend existing CTests for interaction, agent-loop, session-driver, MCP Tasks and
MCP interaction transports. Add focused native-question and approval contracts.
Use existing Vitest/API/session/App-host tests and browser smokes in an isolated
host/store configuration. Cover form injection, wrong project/turn/origin,
changed review data, concurrent/duplicate replies and browser/daemon restart
semantics. No new permissive policy settings are acceptable merely to make a
smoke pass.

Run deterministic end-to-end fixtures with a counted side effect and exactly
matched reviewed/executed fingerprints. Separately run a configured Luna-backed
scenario to verify that the model creates useful questions, reads the answer and
continues the same method. Keep that behavioral evidence separate from CTests.
Suggested acceptance cases:

- Ask project language before planning; answer in the web card; continue with
  the same assignment and original user constraints.
- Ask a decision inside a development method; preserve previous evidence and
  avoid re-running completed steps after answering or reconnecting.
- Request approval of a prepared patch in a test-owned workspace; approval
  applies that exact patch once. Reject/adjust causes no mutation.
- Show a hard-denied operation and an expired/changed proposal without an
  actionable approve button; an ordinary form cannot bypass the policy.
- Display/respond to an external MCP form through the same native panel; retain
  its external provenance and existing remote continuation behavior.
- Render a pending native question in the MCP App before tool completion, with
  client-native form fallback and no widened app tool access.

Completion requires the full create/wait/reply/resume/result chain, not only a
rendered form or a successful tool registration. Remaining limitations, including
lack of executable continuation after daemon restart, must be shown to users.

## Approval wiring notes from the current source trace

The existing source resolver (`agent_bind_project_sources`) copies base native
bindings and rebuilds the sandbox executor for the selected source. Root-only
review wrapping would therefore miss source-resolved build/test calls. Bind
review context before this copy, then carry a host-only prepared-operation
callback into the resolved development request. Evaluate it after
`common_agent_sandbox_resolve_development_target`, before the workspace/runtime
helper can perform side effects. Keep the existing unavailable-runtime and
capability/policy failures; a form must not make an unavailable target runnable.

For `workspace.patch`, prepare the complete replacement under the existing
workspace lock and review its canonical root/source identity and before/after
hashes before `write_file_atomically`. Yield releases the lock. Resume recomputes
preflight and must match the reviewed fingerprint; changed content cannot reuse
the answer. Claim the grant once before dispatch, and record its fingerprint in
the existing change receipt. Unknown side-effect outcomes must not reuse it.

Use an opt-in per-profile allow/ask/deny map for supported operations, retaining
the existing write boolean and hidden-tool rules as the ceiling. Include these
settings in normal profile serialization/fingerprints. The default must preserve
previously authorized behavior, not manufacture extra questions. Concrete
sandbox review material must bind the resolved target/configuration/filter,
source/workspace, runtime policy and command/environment fingerprint. Display
safe command/profile details and environment names; never render secret values.

The first approval sub-sweep adds a typed reply authority to interaction
validation and durable acceptance. Ordinary MCP/native question replies retain
the client default. A future private first-party review adapter must choose the
host authority after authentication and current write-policy checks; actor text
in a form is never sufficient. This authority gate alone does not implement a
producer, approval grant, side-effect adapter or review UI.


## Prepared-operation implementation sweep

The opt-in profile review map now reaches canonical native adapter registration,
including project-source rebinding. A binding factory cannot discard a configured
review requirement. Concrete patch and immutable-snapshot development operations
use `common/agent/operation-review.*`; sandbox descriptor rendering is isolated in
`sandbox-operation-review.h`. The existing schema validator has one internal
library owner, avoiding a tooling/interaction dependency cycle.

The native private review endpoint selects trusted reply authority after checking
caller, project, session, current writes and the exact operation fingerprint.
Ordinary replies and MCP App calls cannot select that authority. Full patch text
or resolved command/snapshot details are rendered by `PreparedOperationView.vue`.
The final one-use dispatch gate checks cancellation after approval and before the
side effect. Durable accepted fingerprint/actor fields remain additive to the
existing task schema.

Remaining separate work: post-reflection checkpoints, optional first-party MCP
App projection and live Luna/browser acceptance. No production deployment or
restart is part of this sweep.


## Resident post-reflection checkpoint sweep

The continuation now carries typed, immutable runtime values in
`interaction-runtime.*`, separate from protocol and persistence. Runtime entry
restores only a matching assignment, retains the effective authorized policy and
remaining budget, and rechecks the current execution envelope. Reflection/research
suspension retains draft/evidence, review checklist/counters, guidance and the
specific acquisition task. Research explicitly binds the enclosing plan ID and
its own per-task native question key. No callback or executable handle is stored
in the frame, and no restart replay is introduced.

Regression fixtures cover ordinary native completion, a host-captured late-frame
consumer, a real reflection/research question, a prior native question followed
by a research question, wrong-scope rejection and suppressed adaptation while
waiting. Final build and regression results are recorded in the verification
page when complete. The shared MCP App and live Luna/browser acceptance remain
separate pending work.
