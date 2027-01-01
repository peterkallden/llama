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

A review proposes `work_plan` with `reason` and a complete `phases` array. Each
phase has `id`, `title`, `objective` and `depends_on`. Objectives include the
outcome and how to assess it. Dependencies name earlier phases; the existing
bounds limit the outline to 16 phases. The host rejects orphaned execution
steps, rewritten executed/closed phases and revisions while a child is active.
Use a new phase for additional work discovered after an earlier phase completed.
Untouched generic phases may be replaced by task-specific outcomes.

The same reflection parser accepts compact DSL:

```text
reflect action revise_plan
guidance "Concretize remaining work"
work_plan reason="Source inspection identified the affected component"
work_phase id="inspect" title="Inspect" objective="Identify the responsible implementation" depends_on=[]
work_phase id="verify" title="Verify" objective="Compare the result with the request" depends_on=["inspect"]
```

Include the exact existing phase identities where work or retained decisions
already exist. Host-issued phase handles are restored through the ordinary
reflection reference projection before revision validation.

## Workflow calls are bounded moments

A remaining ready phase can propose `next_work_kind: workflow` and an exact
host-listed workflow reference in `next_work_goal`. This is a request, not
authority. The runtime compiles the target with the existing route catalog,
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


### Validation snapshot: 2027-01-01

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

Remaining validation work is reliable initial outline refinement before work
starts, and consistently valid review output under the HTTP backend's locally
validated compact DSL. The backend does not enforce the supplied GBNF. The
current implementation is therefore not yet established as reliable autonomous
planned work, despite passing the deterministic integration tests and individual
model demonstrations. Do not remove the outline or checklist safeguards to make
a model smoke pass.
