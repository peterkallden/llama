# Establishment flow root-cause investigation

## Scope

Isolated Luna web-adapter turn for an existing nested CMake source. The task
requests route inspection and either configure/build/test through an authorized
route or a concrete establishment proposal. Installation is explicitly excluded.
No host lifecycle adapter is configured in this fixture. A complete proposal is
therefore a valid fallback; claimed execution is not.

## Observed failure chain

1. A sequential plan scheduled a speculative clarification before inspecting
   its prerequisite discovery result. The question requested authority to draft
   a proposal, although drafting was already part of the task.
2. The reused interaction fixture allowed only six tool calls. Raising its
   isolated budget to sixteen exposed repeated inventory reads rather than
   solving the underlying loop. Production limits were not changed.
3. Reasoning instructions asked for an observation summary and next action.
   Luna repeatedly deferred the requested proposal into that next action.
4. Even after reasoning produced a proposal, reflection described the host's
   intermediate-review notice as an inadequate final answer. The host deferred
   final composition until method progress, while the reviewer demanded final
   composition before allowing progress.

5. The ordinary reflection projection included only `tool:` observations.
   Completed `reasoning:` work products were stored but not supplied to the
   reviewer or final synthesis. A follow-up Luna run produced a concrete
   proposal while reflection still reported that no proposal was evidenced.

6. With work products visible, review still requested unrelated manifests and
   repeated inventories to resolve unprobed environment readiness. The selected
   project method did not state a scoped exit for an unavailable route, and
   the reviewer lacked an explicit list of available operations.

## Corrections

- Planner interaction guidance requires prerequisite inspection and concrete
  decision options before a question. It is included only when the interaction
  tool is available, preserving small unrelated prompts.
- Starter v59 applies the same guidance through the existing clarification and
  establishment procedures.
- Reasoning records the requested work product in its existing observation
  summary, bounded to 4096 characters; next_action is only remaining work.
- The host sets reflection_method_work_review for intermediate review and clears
  it for final review. The reviewer evaluates retained phase work rather than
  the host control notice. Proposals remain distinct from execution evidence.
- The method-phase fixture checks that typed review scope agrees with actual
  draft deferral, including the later final review.

- A separate bounded reasoning-work projection exposes completed reasoning
  observations to reflection and final synthesis, with explicit model-authored
  provenance, escaped boundaries, and omission notices. It is not mixed into
  verified tool observations. Contract coverage checks visibility, completed
  state, source separation, escaping and budget disclosure.

- Establishment orientation now focuses on the selected project and its actual
  dependencies. Existing files can be adopted; unavailable lifecycle execution
  closes as blocked and the method continues to report the proposal.
- Phase review receives the available registered operation names. Remaining
  investigation requires a specific fact and a supported available route;
  unreachable readiness remains an explicitly disclosed unknown.

## Validation

The initial planner/reasoning correction built and passed test-agent-chat-routing
and test-agent-bootstrap. A real Luna run then exposed the intermediate/final
review mismatch above and eventually failed on an invented source-result binding;
it is not counted as a passing end-to-end run. The first scoped-review follow-up still exhausted plan capacity because reasoning
was absent from the model projection. After adding that projection, a subsequent
run returned an accepted proposal but still reached its tool budget while
repeating inventories and inspecting unrelated candidates. Neither run counts
as an unqualified end-to-end pass.


### Final follow-up

- CPU/Cozo/ccache daemon build passed. Four targeted CTests passed: plan context,
  method phases, chat routing and bootstrap (see `ctest.txt`). The first new
  projection test used a budget too small for even its envelope; the fixture
  now tests truncation relative to the complete view and unavailability
  separately. No production budget was increased.
- Real `gpt-6-luna` through the isolated HTTP web adapter: completed, `ok=true`,
  `limit_reached=false`, accepted review, no input request. Five tool calls:
  source inventory, discovery, workspace listing and two source reads.
  Total decoded tokens: 2,034. See `luna-result.json`.
- Final phases: orientation satisfied, proposal/adoption satisfied, actual
  configure/build/test blocked by the absent configured route, report satisfied.
  The accepted outcome covers the explicitly requested fallback proposal; it
  does not establish lifecycle execution or toolchain readiness.
- The isolated fixture allowed sixteen tool calls (six before investigation).
  The successful run used five, below either limit. The earlier looping run
  used fifteen calls before budget finalization. This is one behavioral
  follow-up, not a statistical guarantee across models or tasks.
- Isolated services were stopped and the saved fixture configuration restored.
  No installation, production restart or push was performed. Raw generation
  logs remain temporary and are not committed; the report retains only the
  bounded outcome, metrics and review.
