# Development lifecycle backlog

Status: deferred discussion items, not an implementation commitment. Recorded
2026-12-03. Reuse existing project authority, plan/runtime, template library,
resource/evidence, graph and execution components. No parallel workflow engine
or project/knowledge database is proposed.

## Deferred development capabilities

- [ ] Extend existing orientation with project readiness: approved sources,
  language/project manifests, toolchains, dependencies, analysis availability,
  discovered verification candidates and actual execution routes.
- [ ] Connect discovered build/test needs to reviewable execution-profile
  proposals. The model discovers and motivates candidates; the host separately
  validates and authorizes execution through the existing profile mechanism.
- [ ] Extend guarded workspace changes to coherent groups: file creation,
  directories, moves/removals, preflight conditions including expected absence,
  partial-failure recovery and a shared verification/receipt relationship.
- [ ] Add project-establishment and staged split/migration methods to the
  existing methodology library, reusing current development procedures and plan
  phases. Distinguish an agent project scope from a source repository or module.
- [ ] Improve controlled runtime observations and language-specific build/test
  diagnostics. Validate complete create/adopt/split/repair tasks with actual
  agents in addition to model-free provider/transport tests.

## Candidate shared user-interaction surface

Implementation design: [shared interaction plan](interaction-surface-implementation-plan.md).
The items below remain unimplemented.

Status: design discussion only. Existing implementation is described in
[mcp-interactions.md](mcp-interactions.md). The shared interaction state already
validates flat forms, scopes exchanges, retains continuation state and supports
suspension/resume. Native model clarification-to-form conversion and a web
interaction endpoint/UI are not yet provided by that adapter delivery.

- [ ] Reuse the interaction state and transport projections for native questions,
  decision proposals and host-generated approval requests. Do not equate form
  acceptance or confirmation metadata with an execution grant.
- [ ] Present a concise question/reason, stable option IDs, consequences,
  optional recommendation, free-text alternative and clear decline/cancel
  semantics. Distinguish declining a proposal from cancelling the assignment.
- [ ] Keep interpretation model-owned; keep approval provenance, policy outcome,
  authenticated authority, operation identity and validation host-owned.
  Hard-denied operations cannot become allowed through a user form reply.
- [ ] Bind approvals to the concrete reviewed operation/change, source and
  relevant revisions. Material changes require renewed validation and, when
  needed, a new approval; unrelated prose changes should not invalidate consent.
- [ ] Cover both pre-plan clarification and saved-plan suspension with valid
  existing assignment/continuation checkpoints. Do not manufacture completed
  steps or restart the task after a reply. Preserve receipts and budgets.
- [ ] Test stale/duplicate replies, scope isolation, changed proposals, denied
  policy, cancellation, single execution, human-wait accounting and client
  disconnect. Current interrupted-on-daemon-restart behavior must remain explicit
  unless restart recovery is separately implemented and verified.

## Implementation update: project establishment first slice

See [development lifecycle](development-lifecycle.md). Starter v56 now includes
`project-establishment-v1`, read-evidence instructions and a host-profile driver
for one configure/build/test operation. Discovery supplies non-executable
lifecycle candidates. CMake File API and Cargo metadata provide partial targets;
.NET test enumeration is still limited. Functional fixtures cover all three
systems. Runtime registration of new profiles, dependency acquisition, nested
project selection, cross-call generated-state reuse and agent-driven full-chain
proof remain open. The earlier interaction and grouped-change items above are
historical; see user-interactions.md and workspace-change-groups.md for their
implemented contracts and current limits.

The project-specification slice adds existing-source profile proposals, persistence
and authenticated source approval using the same registry, with host adapter
resolution and snapshot manifest guards. Nested manifest candidates and explicit
unit execution are implemented. The remaining items are dependency/workspace
resolution, individual test enumeration, per-profile deletion UI, runtime/UI
restart smokes and a full model-driven establishment evaluation.
