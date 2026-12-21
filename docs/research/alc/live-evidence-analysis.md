# Existing evidence paths and the ALC workflow join

## Finding

The missing component was not a new task oracle. The previous registration adapter
was exercised by an explicitly registered test contract, but normal daemon code
did not assign `learning_contract_provider`. Existing host checks already own
useful, narrower contracts. The live producer was observing generation and tool
execution before those checks had completed and discarded ordinary successes.

## Traced paths

| Path | Existing producer and consumer | What it establishes | Boundary |
| --- | --- | --- | --- |
| Compact DSL | Planner/chat presentation, shared parser, provider validation | An actual invocation has valid syntax and arguments | Does not establish user intent |
| Workflow result requirement | Runtime independently selects and persists `analysis-result.v1`; `common_agent_verify_workflow` checks before/after execution | Operation arguments align with a bound requirement and returned data contains the requested measures/coverage | The requirement is a separate model task interpretation, not an infallible goal oracle |
| Procedure/user correction | Optional runtime providers build approved teaching relations; observers persist and index them | Explicit verified relation and provenance when a host provider is registered | These provider fields alone do not prove default production registration |
| SemiOracle | Daemon installs its relation provider; scoped stored interactions and native RuleSet checks produce relations | Domain-specific correctness/preference evidence | Current contexts append an assistant action (`host.forced_context.v1`); they are not free-generation ALC cases |
| Teaching publication | Daemon observer persists relation resources and updates the shared material runtime | Durable references available to FlyDelta and ALC collection | Missing context/verifier bytes cannot be reconstructed from approval |
| ALC | Resource importer, source checks, frozen native qualification, study-input builder, shared learner | Source-bound learning after independent admission | Host approval alone never fits or activates a predictor |

Relevant source responsibilities are `agent-runtime.cpp` (requirement selection,
verification and host-authored records), `workflow-grounding.cpp` (existing typed
checks), `agent-daemon-runtime.cpp` (default registrations),
`agent-daemon-flydelta.cpp` (relation persistence), `agent-runtime-execution.cpp`
(saved slice before workflow return/handoff), and `live-learning-source.cpp` (bounded exact
input/execution observation). Numerical ALC primitives are unchanged.

Project `code.inspect` confirmed the current checkout and a compilation entry for
the runtime host. Its index coverage was unknown and freshness was flagged, so
current source reads and native builds/tests remain the evidence for this trace.

## Implemented join

The request-owned producer retains a bounded successful execution until the
runtime driver loads each successful saved slice before workflow return/handoff
can replace its active definition. Waiting until the entire turn finishes would
lose the child workflow contract. This callback is independent of
whether a learning transaction's signal filter admitted an observation; ordinary
successful substeps must not disappear merely because they needed no repair.

The producer accepts a source only when:

1. Namespace/project/session/turn match the request.
2. There is one unambiguous exact generated/executed call and one matching completed step.
3. The workflow declares an existing supported result profile.
4. The saved independently selected requirement validates and matches the call.
5. The latest host `before_tool` and `after_tool` records passed and their requirement/input fingerprints match re-evaluation.
6. The actual retained tool output equals the usable, step-owned saved observation and passes the existing result check.
7. Original-input, collection, family and resource budgets still permit capture.

The first supported profile is the already implemented `statistics.describe.v1`.
The producer publishes the existing `flydelta_verified_execution` source type,
with the original prepared DSL context, the saved requirement, observation/plan
lineage and explicit `verification_scope=workflow_result_requirement` and
`intent_origin=model_task_interpretation`. This is a positive sub-capability
example, not an assertion that the final answer or complete user goal was correct.

The normal daemon installs this path through its existing producer factory without
a new manual `learning_contract_provider`. Ordinary daemon observations carry a
host-attested live origin; controlled harnesses explicitly use controlled origin.
Custom verifiers/contracts remain optional extension seams. No separate store,
evaluator runtime, namespace learner or semantic router is introduced.

Up to eight successful execution snapshots and 8 MiB may wait for the completed
plan, in addition to the existing pending-generation bound. Pending snapshots are
cleared after consumption; duplicate finalization cannot republish the same entry.
Auxiliary exceptions do not change the turn result. Unsupported, ambiguous,
missing or stale evidence is skipped rather than approved.

## Frozen-reference qualification

The native ALC oracle now understands a versioned projection of the saved workflow
requirement and calls the same workflow verifier for the newly generated decision.
Its scope is decision alignment to the recorded requirement. It also requires the newly generated call to match the original invocation,
for options outside the independently checked requirement, such as scan limits.
Omitted and explicit empty grouping remain equivalent under the existing check.
Those recorded arguments bind the result
evidence; they are not substituted for the independently selected task requirement.
A changed option needs new execution-result evidence rather than borrowing a
previous successful result. It does not rerun
external data tools or assert current data freshness/result completeness; those
remain evidence of the original host execution. The stored source-version fields
are replayed as declared bindings, not fetched as newly verified data.

Original model identity is still supplied by fresh frozen-reference execution,
not guessed from a global material index. Source context, verifier, execution
binaries/libraries and relevant workflow implementation sources are bound to the
qualification artifacts. Positive learning still requires a successful native
reference response and the existing explicit study partition/target checks.

## Boundaries retained

Existing full repair qualification still requires distinct baseline, conditioned
and control views. This join manufactures none. SemiOracle forced contexts and raw
layer inputs retain their separate pending adapters. Historical missing evidence
stays missing. An unregistered arbitrary task, a schema-valid call or a generic
successful-recovery signal does not become semantically approved material.

The [final workflow-join checks](results/2026-12-21-workflow-evidence-join.md)
include native negative cases and a fresh controlled Qwen GPU qualification.
