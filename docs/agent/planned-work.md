# Planned work with existing methods

`bootstrap.default:planned-work-v1` is a general phased method for multi-step
assignments. Its procedure establishes the outcome, concretizes the remaining
work, executes ready phases and reviews the complete result. It uses the normal
plan store, reflection, deliberate/research escalation and workflow dispatcher.
Initial planning uses the same dependency-ready phase selection as later
continuations. Both direct steps and proposed plan operations retain their
selected phase identity. A bare reasoning step inherits that phase's objective;
the plan itself continues to retain the complete user assignment.
Planning, drafting and checkpoints receive the same retained method state
without reviewer commands. Only reflection receives instructions for proposing
outline revisions and phase verdicts, so those commands cannot become an
alternative executable plan format.

## One work journal

The immutable blueprint remains the template. Task-only outline revisions are
retained as host-authorized `blueprint_outline` observations. Legacy array
observations remain readable. A `work-outline.v1` observation atomically retains
the revised phases, preserved progress, reason and prior plan version. All phase
selection and reflection projections read the latest outline through the shared
method resolver. No separate work-plan database or Markdown authority is used.

A review proposes `work_plan` with `reason` and the mutable remaining `phases`.
The host merges omitted executed/closed phases from the same saved outline;
the model need not copy immutable text. Each proposed phase has `id`, `title`, `objective` and `depends_on`. Objectives include the
outcome and how to assess it. Dependencies name earlier proposed phases or
retained fixed phases. The merged outline is ordered by its dependencies, and
the existing bounds limit the complete outline, including retained phases, to 16. The host rejects orphaned execution
steps, rewritten executed/closed phases and revisions while a child is active.
Use a new phase for additional work discovered after an earlier phase completed.
Untouched generic phases may be replaced by task-specific outcomes.

If a proposed outline fails review admission, the existing bounded regeneration
retry retains the saved outline and requests phase verdicts/guidance only. The
effective JSON schema or DSL grammar omits outline mutation for that retry, and
local admission enforces the same restriction. The rejected proposal is never
applied. A later normal review may propose another revision; additional steps
can still complete an unfinished fixed phase within its original goal.

The same reflection parser accepts compact DSL:

```text
reflect action revise_plan
guidance "Concretize remaining work"
work_plan reason="Source inspection identified the affected component"
work_phase id="inspect" title="Inspect" objective="Identify the responsible implementation" depends_on=[]
work_phase id="verify" title="Verify" objective="Compare the result with the request" depends_on=["inspect"]
```

Use the exact existing phase identities when refining mutable work. Omit fixed
phases; their identities and decisions remain valid dependencies. Explicitly
rewriting a fixed phase is rejected. Omitted mutable phases may be removed, but
no revision may orphan an existing execution step. Complete legacy proposals
that include unchanged fixed phases remain valid. Host-issued phase handles
are restored through the ordinary reflection reference projection before
revision validation. Consecutive `work_phase` directives may follow `work_plan`
on the same line or separate lines. The decoder splits only top-level outline
directives; quoted text, escaped quotes and lists remain unchanged. The same
field, identity, dependency and total-outline bounds apply to both forms.

Model-facing context identifies the saved task outline with `plan_id`,
`plan_version` and `outline_state`; template previews are labelled separately.
A valid revision in the current review is applied by the host before execution,
so phase decisions may account for that operation without inventing a save tool
or requiring a second model-side persistence operation.

Model-facing method context contains current task fields, stable origin
identities for checkpoint recovery, and retained decisions. Historical template
objective prose remains in the journal. `revision.fixed_phase_ids` and
`revision.mutable_phase_ids` expose the same mutability decision used by the
validator. A remaining phase can already be fixed because a step has executed;
additional steps remain possible within its saved objective. Repair planning receives
that current view and a separate verified evidence projection, not raw historical
outline/review observations that can contradict the current state.

The durable task goal and purpose come from the caller's original objective,
before host method guidance is appended. The initial planner's slice goal is
used for that slice's steps; it does not replace the complete assignment.

The initial planning phase identifies outcomes through reasoning. Method review
saves the structured outline; no plan-saving tool is needed or advertised to the
operation planner. Source inspection and verification belong to subsequent work.

For flat tool argument lines, explicitly string-typed fields also accept bare
text such as `expression: 3+5+7`. Quoting remains the preferred generated form.
Reserved structured/quoted/reference prefixes retain their syntax, and other
field types still follow their declared contracts. Argument repair uses the
same decoder as normal tool calls.

Typed phase verdicts are structured review. Their guidance does not also create
legacy free-text checklist blockers for the same unfinished work. Explicit
issues and previously retained blockers still require explicit resolution.

When an intermediate work review closes every phase, declares the task
satisfied, has no blockers and proposes no executable mutations, the host
advances to synthesis even if the review action is `revise_plan`. This accepts
completed work, not a user-visible answer: the actual response is still
generated and independently reviewed. It must not invoke a planner with an
empty phase frontier merely to produce that response.

## Workflow calls are bounded moments

The host-compiled workflow choice catalog is review-only context. Operation
planning sees its tool catalog and ready phase choices; it does not receive
workflow routes as if they were tools. Method review can propose
`next_work_kind: workflow` for a remaining ready phase and an exact
host-listed workflow reference in `next_work_goal`. This is a request, not
authority. Advisory `next_work_kind` and `next_work_goal` fields may share the
phase line or immediately continue it on the next line. Orphaned, duplicate or
interrupted continuation fields are rejected by the same parser. The runtime compiles the target with the existing route catalog,
validates its envelope and materializes its entry through the continuation path.
The normal call frame retains the caller and its method phase. Child workflows
share the remaining budgets and return through the existing stack.
Existing call admission still applies: a called workflow's own continuations
must declare a return to their caller. Non-returning acquisition pipelines
remain ordinary routes rather than implicitly changing their declared behavior.

The return observation links the child step interval to the caller phase. A
returned child is evidence for phase review, not automatic completion of that
phase or the whole assignment. A recorded request is not replayed without a new
review. Further work may use another workflow, ordinary tools or reasoning.
While a child is active, its reviewer assesses that child's result. Parent
phase verdicts and outline revisions are rejected until control returns to the
parent; the child need not complete the entire user assignment to return.
Drafting, reasoning and review use a display-only view with the called
blueprint's own goal and success criteria. The parent's stored objective,
identity, constraints and phase history remain intact. Resume restores the
matching registered blueprint metadata when available. The shared request starts
with that child assignment; the parent request is quoted as caller input, so
repair planning inherits the same completion scope as drafting and review.
Previous remaining/blocked explanations are model judgments to reassess against
new evidence, not additional user requirements. An accepted compact review
contains its disposition and required phase verdicts, without invented defect
guidance.
Advisory workflows without a declared graph return after the ordinary review
accepts their current scheduled work. That verdict is bound to the exact journal
version. The bounded child summary is retained in the review and linked return
observation, then projected as model-authored work rather than verified facts.
A restart after that verdict can return without replaying the child's tools.

The first version is sequential. It adds neither a permanent coordinator
workflow nor a parallel scheduler. Existing workflow definitions and their
declared nested calls remain the reusable execution structure.

The bounded `plan-context.v1` projection adds a `work_plan` summary with phase
count, phase identities/titles/objectives/statuses, call depth and an explicit truncation
flag. It uses the same outline/progress resolver as execution and review.
Budget exhaustion does not grant extra execution merely because phases were
added; unresolved work remains in the normal checkpoint and continuation path.

## Verification

`test-agent-method-phases` covers outline replacement, preserved closed phases,
dependency validation, bounded projections, compact DSL and consumed workflow
requests. `test-agent-workflow-recovery` exercises direct and nested workflow
calls from an unbound method, cancellation after the atomic call checkpoint and
resumption through the same driver. Shared plan-store fixtures cover revised
outlines and caller phase identity across durable-store reopen.

The optional model smoke uses the existing authenticated MCP delegation path:

```sh
python3 scripts/test-agent-planned-work.py --build build-merge \
  --model-config /path/to/agent-host-config.json --output /path/to/new-results
```

It creates a separate daemon, stores and resource inventory for each read-only
assignment, runs development diagnosis and CSV analysis sequentially, and retains
protocol and generation traces. Use `--case development` or `--case data` to run
one assignment. Repository reads and the standard `resource.read` path are
available; no file mutations or network tools are authorized. Project-scoped
read receipts remain reusable in production, so separate session IDs alone do
not isolate these experiments. Acceptance requires a concrete saved outline, closed phases, an empty
workflow call stack, actual source-read and calculation observations, and the
expected answer. The fixture explicitly sets `limits.max_continuations` to eight;
putting this field under `runtime` would leave the default limit of two active. This fixture does not establish autonomous code modification
or recovery from a process crash during a real model run; those are distinct
from the scripted driver cancellation and durable-store tests.


### Initial validation snapshot: 2027-01-01 (before the follow-up corrections)

The affected binaries compile and all twelve focused CTest cases pass, including
DSL checklist resolution without resource excerpts, phased methods, direct and
nested workflow calls, checkpoint recovery and durable plan stores.

Real Luna HTTP execution has demonstrated both assignments separately:

- Development: concrete phases were saved, the code overview returned to its
  caller, source reads established `left - right`, the reported correction was
  `left + right`, and `math.calculate` verified `2 + 3 = 5`. All phases closed.
- CSV: source reads established `a=3, b=5, c=7`, `math.calculate` verified 15,
  and all phases closed.

These are successful individual runs, not evidence of reliable repeated
execution. Earlier paired runs shared project-scoped resource receipts; the
current fixture now isolates each daemon and resource store. Its first fully
isolated run failed both assignments at the planning/review contract boundary:
the development review omitted an earlier phase, then emitted malformed
`evidence_ids[]`; the data review attempted to revise a phase after reasoning
had already executed within it. No successful outcome is claimed for that run.
The host retained the pending plan and rejected the invalid revisions rather
than changing executed identities or accepting unsupported completion.

At this snapshot, remaining validation work was reliable initial outline
refinement before work starts, and consistently valid review output under the HTTP backend's locally
validated compact DSL. The backend does not enforce the supplied GBNF. The
implementation was therefore not yet established as reliable autonomous
planned work, despite passing the deterministic integration tests and individual
model demonstrations. Do not remove the outline or checklist safeguards to make
a model smoke pass.


### Follow-up validation: 2027-01-02

All fifteen focused CTest cases pass after rebuilding the affected components.
Coverage includes both ordinary work acceptance and a satisfied `revise_plan`
work review proceeding to answer generation, followed by a separate final-answer
review. Older accept reviews without an explicit task outcome remain supported.
Typed phase guidance does not create duplicate legacy checklist blockers;
explicit issues and existing blockers still require explicit resolution.

The isolated Luna HTTP compact-DSL run `planned-work-20270102f` completed both
assignments with concrete saved phases, all phases closed, and no outstanding
workflow call frames:

- CSV passed every harness criterion: `repository.read` retrieved `a=3, b=5,
  c=7`, `math.calculate` returned 15, and the reviewed answer reported 15.
- Development returned the correct diagnosis (`left - right` should become
  `left + right`), calculated `2 + 3 = 5`, and returned from code overview to
  its parent. It used `repository.search` rather than `repository.read`, so
  the harness's explicit-read criterion failed. The complete run therefore
  remains a failed test, despite the correct reported result and closed plan.
  The answer disclosed that semantic analysis was unavailable.

This is evidence that the revised orchestration can complete these assignments,
not evidence of reliable repeated execution. Earlier runs still document invalid
model outline revisions and malformed or undeclared DSL references. No acceptance
criterion, immutable-phase rule, evidence gate or production model profile was
relaxed for this result. The separate JSON diagnostic exposed the completed-work
empty-frontier transition bug; its native format was confined to a temporary test
profile and is not compact-DSL validation.
