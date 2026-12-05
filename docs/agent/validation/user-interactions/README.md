# Shared interactions implementation verification

## Host foundation sweep - 2026-12-03

Implemented the shared operation store behind the existing MCP Task facade and
extracted dispatcher assignment ownership from the MCP-specific adapter.
Storage schema, MCP projections and legacy fingerprints are retained. The generic
fingerprint function accepts an explicit method/domain; the MCP facade preserves
its historical `tools/call` domain.

Built with the existing CPU/Cozo/ccache configuration. Five selected CTests
passed with no skips: interaction, shared assignment owner, MCP Tasks, MCP
interaction transport and daemon MCP configuration. See `host-ctest.txt`.
The new assignment test checks single admission/resume, wrong-project/catalog
rejection, write-authority narrowing, original command ceilings, compute-time
preservation, unchanged continuation budgets and idempotent cancellation.

An initial new test exposed both a mistaken assertion and a ceiling check using
`optional<bool>` presence instead of value. Both were corrected; the retained
successful tests check explicit false against a caller whose write ceiling is
true. No policy relaxation was used to pass the tests.

This sweep does not verify native model question generation, pre-plan input,
policy approval, browser interaction or model behavior. Those remain planned.
No production restart, package installation, global SDK changes or push.

## Saved-plan native question sweep - 2026-12-03

Added the assignment-bound `interaction.request` native tool, host-authored
interaction origins and origin persistence in existing operation records.
The starter library is v55 and references `user-clarification-v1` from the
existing development methods. No library import or installed package changed.

Six CTests passed without skips; see `native-ctest.txt`. The runtime loop test
asks using its last allowed tool call, accepts input and finishes the same plan
with zero calls remaining. Direct tests cover absent assignment context,
idempotent question creation, changed-content rejection, recommendation
validation, explicit decline and rejection of model-authored approval kind.
Task and transport tests preserve existing remote exchange behavior.

The initial method test caught a missing procedure reference in one change
blueprint; references and the expected procedure count were corrected before
the final run. This remains model-free proof: pre-plan/research checkpoints,
per-operation approvals, web/App presentation and Luna validation are pending.

## Pre-plan route continuation sweep - 2026-12-03

Added a typed `route_selection` checkpoint alongside the saved-plan checkpoint.
The existing selector can request a clarification for input-capable assignments.
The host materializes it with the shared native helper and returns before plan
creation, family selection, synthesis, reflection or learning. Resume retains
prompt/answer identity and execution/tool/revision/step ceilings.

Thirteen selected CTests passed without skips; see `preplan-ctest.txt`. A scripted
runtime-driver test covers question -> plan-free suspension -> acceptance ->
continued inference containing the accepted answer. A separate selector test
covers compact DSL; the driver fixture uses native format. Existing flexible
workflow format, continuation, package and blueprint contracts also pass.

The expanded catalogue test caught an incorrect addition of a session-state
question tool to the strictly read-only `code-analysis` profile. The tool was
removed from that profile; the existing read-only assertion was preserved.
New DSL fixtures were corrected to use the existing DSL syntax and quoted
whitespace-bearing scalar values. No alternate parser was added.

This is scripted/model-free verification, not Luna or browser proof. The
session-host stage guard compiled in the normal daemon build, but full live
transport -> session-host -> inference confirmation remains part of the final
smokes. Research-phase input, policy approvals and web/App presentation remain
pending. No push, installation or production restart was performed.

## Research acquisition and accepted-input projection - 2026-12-03

Fifteen selected CTests passed without skips; see `research-ctest.txt`. This adds
research-runner pause/resume, budget preservation, elapsed-time serialization,
retained-inventory identity, strict plan-ownership observations and native input
projection to the earlier verification set.

The runner test pauses an acquisition without spending a source call or a
completed iteration, rejects a missing task ID, and resumes the same task once.
Normal next-task scheduling after that completed source operation remains valid.
The factory test proves that input resume retains old ceilings, no-progress and
elapsed counters, while a distinct execution retains its existing new-budget
behavior. The first failing restoration exposed duplicate source-ID creation
from re-inventorying the same execution; input resume now reuses the saved
inventory exactly.

The shared input projection is exercised through pre-plan chat continuation and
research assessment/comparison generation. Tests check that accepted decisions
reach those messages, external form data does not, and native decline discards
unsubmitted content. Plan tests reject a forged ownership-release observation.
The late-escalation guard is tested as an explicit unsupported boundary rather
than an unresumable pending form.

These are model-free and scripted generation contracts. No live Luna or browser
proof is included. Per-operation approval, web/App presentation and a complete
post-reflection review checkpoint remain pending. No package installation,
production restart or push was performed.

## Native form response correlation - 2026-12-03

Fifteen selected CTests passed again; see `form-identity-ctest.txt`. A regression
test sends the first question's accepted response while the second question with
the identical schema is pending. The second form remains unanswered and keeps
its own response ID. Same-step replay still returns the recorded answer.
The native ID now derives from the existing host operation key rather than a
fixed request-map key. External MCP request projection retains its existing
operation-bound namespacing. No deployment, restart or push was performed.

## Transport caller binding - 2026-12-03

The daemon executable and affected contract targets built with CPU/Cozo/ccache.
Four selected contracts passed (caller scope, assignment owner, MCP Tasks and
MCP interaction transports); see `caller-ctest.txt`. The daemon tool-event
contract also passed separately. Scope tests reject JSON principal spoofing,
wrong namespace/project, unauthorized tools and private host calls from Apps.
They preserve explicit false write flags and bind permitted selected projects.
The project-source administration gate now checks the optional write flag by
value. These checks do not constitute web/approval or model-backed acceptance.

## Shared native assignment service - 2026-12-03

The daemon and affected targets built with CPU/Cozo/ccache. Four selected CTests
passed without skips; see `service-ctest.txt`. The assignment contract now uses
the shared store through submit/wait/reply/resume/result. It rejects wrong
session/project, request-ID reuse with different input, private App access and
unbound caller metadata. A duplicate answer dispatches no additional slice;
a host configuration change prevents resume and records failure.

The existing MCP Task test also checks that session/fingerprint binding survives
recovery in the fixture and Cozo backend, with no replay. Transport smokes remain
model-free. Native web presentation, concrete operation approval, MCP App
presentation and live Luna acceptance remain pending. No production service was
restarted and no package was installed or pushed.

## Native web question projection - 2026-12-03

Eighteen selected CTests passed without skips; see `web-ctest.txt`. This includes
the complete installed frontend suite, the host/MCP regression set and the new
HTTP projection smoke. The web executable and the Vue production bundle built.

The HTTP smoke runs a private web process against a counted daemon fixture.
It verifies admission, chat-metadata task lookup after reconnect, scoped replies,
wrong-project/authentication/Origin rejection and no extra fixture effect for a
duplicate reply. The actual dispatcher/store single-resume contract remains a
separate C++ check, not an assertion inferred from the mock.

Frontend cases cover escaped question text, no automatic recommendation
submission, disabled ordinary-form policy approval, one submission with later
Task polling/replies, polling detachment without host cancellation, reload
reattachment without a new user turn, and cancellation after connection loss.
The initial smoke fixture used an invalid chat identifier; it was corrected to
the existing `web-` contract without changing production validation. Type checks
also caught an async-ref narrowing issue; the state reader now explicitly reads
the current assignment after the asynchronous operation.

These are model-free transport/UI contracts. Live Luna inference, browser
acceptance, concrete operation approval and MCP App projection remain pending.
No production daemon was restarted, installed or pushed.

## Approval-response authority boundary - 2026-12-04

The daemon and four selected contract/transport targets built with CPU/Cozo/ccache.
All four CTests passed without skips; see `review-authority-ctest.txt`. Cases
reject forged authority text and ordinary Task updates for policy approvals,
reject approval with revoked writes, require durable authority before resume,
and prevent duplicate replies from dispatching again. Native/external form
compatibility remains covered by the transport fixture. This is the approval
reply boundary only; prepared-operation gates/UI and live model/browser proof
remain pending.

## Prepared-operation review sweep - 2026-12-04

Added the opt-in profile review contract and native patch/build/test producers,
trusted review endpoint, one-use dispatch grant, durable accepted fingerprint,
and concrete web review presentation. No new operation store or scheduler.

The frontend production build passed and all 128 frontend tests passed. The final CPU/Cozo/ccache build passed for all affected targets and all 19
selected CTests passed without skips; see `prepared-operations-ctest.txt`. This
includes the isolated HTTP web-interaction smoke, durable Cozo review records,
source rebinding, one-use dispatch and the runtime last-tool-call resume case.
The adapter precheck caught a deny guard accidentally placed in source snapshot
reading instead of patch dispatch. The guard was moved to the patch adapter and
a regression checks both deny-on-no-op and continued snapshot availability.
A separate owner-fixture precheck was missing the operation key that the real
runtime binds before dispatch; the fixture now establishes that same contract.
Another precheck correction reads approval evidence from its immutable change
receipt rather than expecting it in the short inline tool response.

The connected analysis tool reported unresolved symbols and incomplete/stale
index coverage; its output was not treated as complete call-graph evidence.
The reconnect test also covers immediate completion after review while polling is
disconnected, so the web UI releases its busy state and reloads history.
Live Luna/browser acceptance remains unrun. No push, installation or production
restart was performed.


## Resident reflection continuation - 2026-12-04

Implemented the typed resident checkpoint and post-reflection native input path.
The initial targeted runtime test reached the resumed final review, where the
fixture incorrectly accepted an unresolved checklist after declined acquisition.
The production validator correctly rejected that. The fixture now reports a
bounded refusal with the unresolved needs retained, rather than weakening the
review validator. Additional fixtures cover successful ordinary/late-frame
completion and a question before reflection followed by a research question.

Source tracing also found that late research must explicitly bind the enclosing
plan ID, and that native research questions need their acquisition task identity
instead of the previously executed plan step. Both integration seams are fixed.
The final CPU/Cozo/ccache build passed for all affected targets. All 19 selected
CTests passed without skips; see `runtime-checkpoint-ctest.txt`. This includes the
128 frontend tests through the web-workspace check and the isolated HTTP smoke.
The producer fixture covers a question before reflection and another acquisition
question after escalation. A separate consumer fixture checks retained mode,
guidance, review allowance, exhausted tool budget and wrong-scope rejection.
An observer fixture receives no adaptation call while input is outstanding even
when an earlier step produced a learning signal. No live Luna/browser proof is
claimed. No push, installation or production restart.


## Resident pre-plan admission correction - 2026-12-04

The first live Luna/browser reply exposed a missing seam in the earlier tests:
the resident admission helper required an active plan for an answered
`route_selection` checkpoint, while the scripted driver correctly supported
plan-free route continuation. The helper now accepts only an answered native
route question with the same turn, saved prompt and no plan cursor/version.
Other stages retain normal active/blocked plan lookup and version checks.

The affected resident/daemon components rebuilt successfully with the existing
CPU/Cozo/ccache configuration. All 20 selected CTests passed without skips; see
`resident-route-ctest.txt`. The added resident test checks valid plan-free input,
unanswered input, another turn, an injected cursor, an unrelated question and
ordinary missing/changed/terminal plans. The live rerun is recorded separately
in `luna-web-smoke.md`; this contract pass is not its behavioral result.

## Live web findings and control/catalog corrections - 2026-12-04

The isolated Luna browser run produced a native pre-plan question and accepted
its answer. It exposed three integration failures beyond the scripted driver:
front-door Host/Origin mismatch, plan-free resident admission and control queue
starvation. The first two were corrected in the preceding sweeps. The new
single-worker starvation reproduction failed before the control-path correction
and passed afterward; all six targeted CTests passed (`control-lane-ctest.txt`).

Generation traces then established a distinct catalog-lifetime failure: the
initial `repository` family choice removed `workspace.patch` from every later
method slice. Multi-phase standalone blueprints now retain their authorized
catalog; ordinary family-filtered plans remain unchanged. The routing test
checks both behaviors (`phase-catalog-ctest.txt`). See `luna-web-smoke.md` for live
acceptance status; a question/answer alone is not proof of an approved write.

The extended follow-up suite passed 23/23, including `test-plan-json`; see
`final-chain-ctest.txt`. A real host-tool-selection fixture without a container
backend exposes the policy-gated native patch and hides build/test. A durable
91-byte step identity resolves its saved output, while an absent source is
rejected. The shorter model-facing alias contract is unchanged. The live rerun
is tracked separately and is not included in this model-free pass count.

The review-contract follow-up also passed 23/23 (`review-contract-ctest.txt`).
The real native selection fixture checks the effective `ask` description and
explicit patch-operation schema as well as policy gating and backend filtering.
This remains separate from the live model-backed acceptance result.

Stable plan-tool registration passed the same 23 selected CTests
(`stable-plan-catalog-ctest.txt`). The final-consumer follow-up passed four
focused CTests (`review-consumer-ctest.txt`), including actual planner generation
from the selected native tool view. It asserts that the effective `ask` policy
survives the planner's second compact-description rendering. Appending it after
the compact schema had made it visible in the tool view but absent from the
model's prompt; it now belongs to the source description before rendering.


## Interaction follow-up - 2026-12-05

See [the follow-up report](followup-2026-12-04.md) for the shared 512-character
goal bound, source/family projection corrections, nullable-schema rendering and
registered real daemon/web review-chain test. The existing suite passed 25/25
and the new chain passed all five scenarios. Live Luna reached its native
pre-plan question; completing that run remains pending an authorized test answer.


## Completed Luna acceptance - 2026-12-05

The [finalization report](luna-finalization-2026-12-05.md) records the first complete real Luna/browser question, trusted approval, patch, readback and accepted final response in this follow-up. It includes the reproduced work-review/final-answer boundary correction, seven passing contract/smoke tests and whole-run generation usage. Earlier failed runs remain documented rather than being relabeled as passes.


## Retained phases and connected planning

Initial and continuation planner instructions no longer impose a planning stop
at every method phase. A selected ready phase is the bounded chain's entry
point. Existing result bindings and saved operation-review continuation carry
execution through dependent work. Review guidance explicitly reuses saved
phase verdicts and accepts delta verdicts without discarding omitted decisions.

The method contract test verifies retained closure and a connected two-tool
plan with a dependent result binding and exactly one planner call. The same
scenario runs in the development-method smoke. All three targeted tests passed,
including the real daemon/web review chain; see `phase-chain-ctest.txt`.
The implementation changes planning guidance and tests existing durable state
and continuation mechanisms. It adds no second phase store, new approval path
or raw-evidence compactor. No fresh Luna efficiency measurement was performed.


The [real Luna connected-planning check](luna-phase-chain-2026-12-05.md) completed the reviewed file change but used 28 generation calls versus the earlier 16. The model repeatedly questioned evidence of review-before-edit despite actual browser approval. No overall efficiency improvement is established; the report records the misleading final qualification and the next receipt-projection investigation.
