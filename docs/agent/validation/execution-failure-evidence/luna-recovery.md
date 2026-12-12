# Luna lifecycle and debugger recovery validation

Date: 2026-12-11. Isolated authenticated daemon/web instance, Cozo storage,
CPU host build with ccache and eight build threads. The disposable CMake project
contains `left=2`, `right=3`, and an incorrect subtraction; its test expects 5.
The model is asked to configure/build/test, inspect retained failure evidence,
inspect execution/variables with the native debugger, and terminate the session.
Source edits are prohibited in this scenario.

## Observed failures and corrections

1. A lifecycle target was called through `development.test`. The host classified
   the operation mismatch as argument validation, so reflection was explicitly
   bound to the same wrong tool. The unchanged-call guard correctly rejected the
   repeated call. Wrong operation is now a non-retryable conflict; missing
   arguments on the correct lifecycle tool remain argument validation.
2. Restricted non-validation reflection also constrained replacements to the
   original tool in both its schema and acceptance check. Registered replacement
   tools now retain their own argument schemas. Unchanged failed calls and
   unrelated step replacement remain invalid.
3. In the first corrected Luna run, configure/build passed and CTest failed as
   intended (`addition` printed -1). The durable receipt and logs existed, but
   the failure result omitted its receipt URI and runtime discarded structured
   failed-tool output. Luna consequently used the snapshot as a receipt, then
   repeatedly inspected source metadata until the step limit. Failed lifecycle
   output now includes the retained receipt URI; runtime records structured
   output under `result` beside the authoritative `failure` envelope.

These are integration/recovery corrections, not extra retries or a claim that
a red verification is successful. Debug read exposure was corrected to match
its existing backend checks; mutation reviews remain in place.

4. A second rerun confirmed that storing the failed output was insufficient:
   successful-output views intentionally excluded failed steps, and the shared
   continuation context retained only failure metadata/arguments. It now uses
   the existing observation projector to expose at most 1536 bytes of failed
   result evidence per operation, with explicit truncation/omission markers.
   Planner and reflection share this view; full logs remain resource reads.

5. The production provider/adapter chain independently discarded failed output
   and resource references before runtime could record them. The native provider
   now preserves bounded structured failure evidence and resource/dataset links;
   both synchronous and asynchronous runtime conversions preserve them. A
   provider-to-runtime regression fixture covers the previously bypassed seam.

6. After provider repair, Luna used the real execution receipt and called
   `diagnostics.failure_summary`. It then repeatedly inspected resource metadata
   instead of log bytes, exhausting plan storage before debugging. Resource
   inspection now explicitly states `content_included: false` and points to
   `resource.read`; its registered description makes this distinction explicit.

The continuation fixture also exposed stale budget assumptions: a method adds
its continuation allowance to `max_iterations`. The one-round fixture now uses
the host's carried absolute budget, and accepts a bounded evidence answer while
still asserting no extra execution and preservation of unfinished method work.
No production budget was enlarged.

7. With metadata guidance, Luna read complete lifecycle/test logs and correctly
   identified configure/build success and `addition` failure with printed -1.
   Reflection then supplied inexact excerpts (including a missing percent sign).
   Exact-match validation remains mandatory; its error now identifies the
   substring mismatch and directs the model to copy a short literal segment or
   omit optional excerpt assessments rather than fabricate an exact quote.

8. Luna reached `debug.start` against the real retained lifecycle receipt.
   The next `debug.inspect` was rejected before dispatch: its catalog risk was
   session-state while its adapter marked it policy-gated. Native-provider
   exposure and runtime batch admission consequently disagreed. It is now
   consistently a local read with backend session/reference checks intact.
   Mutating debug operations keep their reviews. A provider-to-runtime test
   covers exposure, read-only classification and execution. Descriptions also
   clarify that DAP `stopped` means paused and still needs termination.

9. A separate guided Luna run reached real debugger threads/stack inspection.
   Its stack call omitted `reference`, which was incorrectly reported as a
   backend execution failure. Missing action-dependent generation/reference
   arguments are now classified as validation failures with concrete guidance.
   Descriptions identify the issued thread/frame/variable reference chain.
   Breakpoint mutation also had an incompatible session-state risk classification;
   it now matches its existing sandbox/review gate. No gate was removed.

10. The DAP adapter's initial loader stop was indistinguishable from a source
    breakpoint after its event had been consumed. The session now retains the
    bounded stop reason across repeated status reads and clears it on resume
    or termination. This prevents a loader `SIGSTOP` from being mistaken for
    the requested breakpoint.

11. The debug workflow performed a fresh status read after every inspection
    and breakpoint update, even though these replies already carry the current
    state and stop generation. Starter v65 routes those responses directly to
    the decision phase. Continue and stepping still observe status because
    execution may have changed asynchronously. The workflow retains its
    existing tool, plan, and policy budgets.

12. With the shortened graph, Luna reached the requested source breakpoint but
    then issued another continue using a thread reference from the preceding
    stop generation. DAP correctly refused that stale reference. Starter v65
    distinguishes the initial loader stop from the requested source breakpoint,
    requires inspection at the latter, and requires fresh issued thread
    references after every resume or step.

## Verification

The adapter, catalog, reflection routing/schema, failed-tool output, DAP,
and workflow graph contracts are checked separately from model behavior.
Ten focused CTests passed after starter v65. The real DAP smoke passed for
CMake/C++, Cargo/Rust, and dotnet/C# with breakpoints, variables, stepping,
reference checks, and cleanup. A direct same-session inspection of a Luna
debug session also reached threads, stack, scopes, and variables and then
terminated the session. Variables observed at the entry breakpoint precede
initialization and cannot be interpreted as the program's calculated result.

The earlier Luna web runs did not meet the end-to-end acceptance condition:
their outer HTTP task was marked complete while the nested turn reported
`limit_reached` or `response_generation_status: errored`. They demonstrate
the individual successful tool transitions above, not a completed model-led
debugging task.

The starter-v64 guided run reached the source breakpoint, then incorrectly
continued again with a thread reference from the preceding stop generation.
The backend rejected the stale reference. The starter-v65 guided run used a
fresh thread reference after the source stop and terminated the session. It
still did not inspect stack, scopes, or variables at that stop. Reflection
correctly rejected the draft as incomplete and requested more evidence, but
the graph was already terminal after termination and has no declared
evidence-review continuation. The turn therefore failed rather than reporting
a successful inspection. This is a remaining workflow/lifecycle gap, not a
DAP or CTest pass failure. The generic debug workflow currently permits early
close; a correct repair must preserve early close for unavailable or bounded
cases while making task-required inspection completion reviewable before
termination. Repeated wording changes alone do not provide that contract.

No production daemon was restarted and no branch was pushed for this sweep.

## Review before cleanup (starter v66)

A finish request now enters a declared completion review before termination.
The review can request more inspection while the session is live, approve
completion, or permit cleanup with a concrete limitation. Workflow choices
receive the existing bounded retained-observation projection (4096 characters)
so the review can distinguish earlier evidence from unperformed work.

The first rerun exposed a generic engine gap: adjacent model-choice transitions
were parsed but continuation admitted only one before expecting a tool. The
engine now traverses up to 16 distinct declared decision transitions, retaining
their choice aliases for replay and rejecting cycles without an intervening
operation. The debug graph regression covers the choice-to-review-to-terminate
path. Eight focused workflow, bootstrap, continuation and DAP CTests passed.

With the decision-chain correction, the second isolated Luna run passed the
previous adjacent-choice failure but repeated current-generation thread reads
until the execution limit. Its outer task was completed, but the nested result
had `limit_reached: true`, an empty response and errored response generation.
It is not an accepted model-led inspection. The normal pre-close review path
is covered by contract tests; model progress and cleanup at hard budget
exhaustion remain unproven by this run. The isolated daemon was stopped after
capturing the result, which closes its in-memory debugger sessions.

## Versioned read reuse and compact debug evidence

The host now applies opt-in `x-agent-read-reuse` metadata to identical,
successful, untruncated reads within a route. Debug threads/stack/scopes/variables
opt in with `stop_generation`; status does not. A changed identity or intervening
mutation permits a new read. Model-generated duplicate reads receive one bounded
argument correction before existing workflow reconsideration.

The existing compact observation renderer omits repeated debug capabilities
and event lists, retains runtime response/stop facts, and labels inspections
with their executed action, generation and reference. Raw observations are
unchanged. Regression tests exercise opt-in reuse outside reflection, changed
read identities, mutations, and retention of runtime facts in the compact view.

The first model run progressed to reference-bearing inspections, then exposed
an overly strict decision-cycle check: review could not return to a different
choice at the same decision transition. The guard now tracks transition/choice
pairs with the existing overall bound, allowing a review-to-inspection return
while rejecting repetition of the same pair without an operation. The graph
regression exercises this return before final termination.

The return-path regression also exposed an exhausted `finish` choice: requesting
review once consumed the only permitted finish request. Starter v67 permits up
to eight finish requests so a completed inspection can return for another review;
actual completion/limitation approval and session termination remain single-use.
Nine focused CTests passed with this package and the final binaries.

A subsequent Luna run still chose finish immediately after review requested
inspection. Decision-chain filtering now removes already traversed fixed
transition/choice pairs from the next candidate set in that same chain. Other
declared choices remain available; the host does not select an inspection
operation. Nine focused CTests pass after this correction.

The final isolated Luna run completed successfully: outer task completed,
response generation completed, and `limit_reached` was false. It continued
from the initial SIGSTOP to main.cpp:2, fetched current-generation threads,
stack, scopes and variables, terminated the debug session, and produced an
accepted final answer. The answer explicitly treated the reported entry-point
locals as potentially uninitialized and did not conflate them with the prior
CTest output -1. This validates the guided model-led inspection and normal
cleanup path, not the complete original build/test/repair scenario or cleanup
on hard execution-budget exhaustion. Those remain separate verification work.

## Full lifecycle Luna rerun

A fresh-session full lifecycle rerun failed before configure/build/test. Luna
inspected project files and invoked `debug.start` with a receipt reference that
was not present in the new session scope; the host rejected it with
`tool.diagnostics.failure_summary.invalid_receipt`. Final reflection correctly
identified that lifecycle execution and failure evidence were missing and the
turn failed. This does not invalidate the earlier guided debug success, but the
full lifecycle chain remains unverified. The exact source of the selected
receipt reference requires further investigation before a code correction.

## Host-bound debug references

Workflow session/generation and causal receipt bindings are complemented by
session/generation/kind-bound target handles in DAP responses. The service
resolves issued handles and binds a missing reference only for a sole candidate.
Model schemas use string handles; canonical clients retain numeric compatibility.
Real C++, Rust and C# DAP smokes passed the handle-based stack/scopes/variables
path, stepping, reference rejection and cleanup.

The first Luna handle run exposed an integration error in read reuse: it
compared saved model arguments, which now intentionally omit host-bound
generation. Consequently a new-generation thread read was treated as repeated.
Versioned read reuse now compares executed host-bound arguments. Ordinary review
reads retain their existing model-argument comparison. The regression fixture
includes saved model arguments with the generation identity omitted.

After the identity-comparison correction, the isolated guided Luna run completed
with response generation completed and `limit_reached: false`. Model argument
traces supplied actions and issued thread target handles while canonical calls
contained host-bound session and stop generation. The run reached main.cpp:2,
reported stack and local-variable observations, terminated the session and
passed final review. It preserved the initialization caveat for entry-point
locals. Eight focused CTests and real C++/Rust/C# DAP smokes passed. This proves
the debug-reference migration path; the separate unrestricted full lifecycle
scenario and hard-budget cleanup verification remain outside this result.

## Codex profile and analysis response budgets

The Codex audit example exposes debug.start/inspect/control/breakpoints and
uses development.discover for adapter inventory. Podman and the native lldb-dap
profile use the existing development image; mutations retain ask review.
Isolated stdio discovery confirmed all four debug tools. A large real
code.contracts request returned code-contracts-compact.v1 with full JSON evidence
in an issued resource rather than tool_result_too_large. A context.resolve
request at 2500 characters returned an observed whole-line source preview with
read_ref and continuation, instead of dropping the whole requested section.
Four focused CTests (adapters, MCP app bridge, chat routing and configuration
bootstrap) passed. Tests used separate Cozo/resource stores; no model inference
or running-program launch was needed for this packaging validation.

## Planner structural repair follow-up

The full lifecycle run first failed at HTTP plan-schema validation: a step
matched neither tool+args nor mode+objective. The existing bounded structural
retry now spells out those alternatives and asks for observed prerequisites
before dependent execution, without fabricating fields or relaxing the schema.
The focused chat-routing CTest passed after rebuild. The next Luna run produced
an executable plan, but selected the debug route before a fresh lifecycle run
and failed on an unavailable receipt. This does not demonstrate a completed
lifecycle or prove the prompt change alone caused schema success. The remaining
integration issue is prerequisite handling/route recovery for debug without a
retained receipt; the guided debug success remains a separate result.

## Debug prerequisite method and phase bindings

The dedicated debug blueprint previously required a graph whose launch assumed
an already retained receipt. Starter v69 uses the existing reviewed-method
runtime for reproduction, inspection and closure; the retained-receipt graph and
failure-summary handoff remain installed. Replanning binds a sole successful
complete source snapshot and a sole open debug session through existing host
argument bindings, preserving explicit bindings and refusing to choose among
multiple candidates. Planner structural-repair guidance includes its actual
step limit.

Eight focused continuation, routing, bootstrap and workflow tests passed before
the final description-only package revision. A Luna run reached a fresh snapshot,
CMake configure/build/test, failure summary, log read and debug.start; it then
exposed missing method-path session/generation binding, now added. The next run
used reproduction rather than the retained-only graph but failed on a fabricated
lifecycle_candidates[0].target binding, followed by reflection confusing evidence
id e3 with a resource alias. The shared test project also exposed 111 historical
resource candidates. No full-chain pass is claimed. Remaining work concerns
adapter-target selection provenance and resource/evidence alias separation in
recovery; historical inventory relevance needs independent checking.

## Typed lifecycle choices and resource identities

Discovery now supplies an execution binding only for a unique compatible,
executable adapter. Ambiguity remains an explicit choice. Model resource-read
schemas enumerate issued identities and accept declared result bindings; they
reject evidence aliases as resource IDs. The common schema validator now enforces
string patterns, which the new evidence-alias regression initially exposed as
missing. Inventories prioritize current-session resources and then recent
acquisitions, retaining scope checks and stable handles within each request.

The daemon rebuilt successfully and all eight focused runtime JSON, adapter,
routing and flexible-workflow CTests passed. An isolated Luna run with fresh
Cozo/resource stores and a newly approved source reached discovery and snapshot,
but invented `CMake` as the execution target. The source gate mislabeled this
unknown target as a permanent authorization denial; subsequent repair eventually
referenced an undeclared `$lifecycle` alias. This run is not a lifecycle/debug
pass. The follow-up distinguishes unknown targets (correctable validation) from
known targets excluded by source policy (unchanged permanent denial), with
regression coverage for both. The build tool description identifies the issued
execution binding rather than a build-system label as its target.

After rebuilding the correction, the same eight focused CTests passed (8/8).
The next Luna run used another fresh project. It selected the issued adapter and
unit, initially guessed a nonexistent snapshot output field, then corrected that
binding using the reported fields. Configure and build passed; the deliberately
failing CTest produced a retained lifecycle receipt. Resource inspection,
failure-summary generation, two bounded log reads, debug.start and a threads
inspection succeeded. No evidence-ID/resource-ID mix-up occurred in this run.

The turn still failed before stack/variables inspection and normal termination:
reflection repair reached the plan store's fixed 16-step capacity. This is a
separate storage-capacity/continuation issue, not proof of completed debug or
final-answer review. There is no runtime configuration override for that store
limit; no production limit was changed for this test. Shutting down the isolated
test service cleaned up the open debug process. The initial mistaken snapshot
pointer remains evidence that explicit model bindings can still be wrong and
must remain validated. Neither this run nor the CTests establish a full-chain
Luna pass.

Local evidence: `/tmp/typed-reference-target-build.log`,
`/tmp/typed-reference-target-ctest-final.log`, and isolated test results
`/tmp/agent-luna-clean-tuneh4dp/budget16-result.json`. These are disposable local
artifacts, not committed production data or required documentation dependencies.

## Temporary 32-step diagnostic

The requested isolated rerun with a temporary Cozo plan capacity of 32 is
analyzed in [Luna budget diagnostic](luna-budget32.md). It did not exhaust that
capacity: repeated executable-availability reasoning was followed by an external
HTTP 400 `pc_blocked` rejection. The saved plan has 16 steps and successful model
responses report 247,567 total tokens over 18 calls, versus 697 ms sandbox wall
time. The prior 16-step failure was a rejected four-step slice at 13 stored
steps, rather than 16 already persisted steps. The temporary constructor change
was reverted and the ordinary daemon rebuilt. No permanent limit change or
installed-agent replacement was made.
After restoration, the same eight focused CTests passed (8/8). The worktree
contains no remaining Cozo constructor or plan-policy change from the experiment.

## Orchestration corrections 1-3

Continuation slice bounds now conservatively prevent repair allowances from
inflating new-step capacity. The routing regression includes one remaining slot
and two repair candidates. Snapshot results expose a typed resource_uri output,
so the existing bare-alias dataflow resolver can bind the snapshot without a
model-selected field name. Explicit bindings are still validated.

Failure summaries now include debug_replay guidance for snapshot-backed build
receipts. It identifies receipt-backed rebuilding and states that the old binary
need not survive. Adapter and program remain caller choices; the recipe carries
no execution authorization. Adapter regressions verify these properties.

The daemon and affected test targets rebuilt with ccache and eight threads.
All eight focused adapter, routing, runtime JSON and flexible-workflow CTests
passed. Logs: /tmp/orchestration123-build.log,
/tmp/orchestration123-adapters.log and /tmp/orchestration123-tests.log.
No new model smoke or full-chain Luna pass is claimed by this correction.

## Luna retest after orchestration corrections

An isolated fresh-project run at d7c0b7595d used the normal 16-step limit. It
finished unsuccessfully after 60.8 seconds: `plan step limit reached`. Discovery,
snapshot and lifecycle ran, with configure/build passing and the intentionally
failing addition test reporting -1. The model's bare snapshot alias resolved
without the previous guessed-pointer failure. It read output and called failure
summary twice; it did not start or terminate a debugger session. After the test
failure it repeatedly reasoned that a pre-existing debug session or target had
to be established, despite the receipt-backed rebuild route. The debug replay
guidance therefore did not produce the intended behavioral result in this run.

The trace records 23 successful model calls: one route selection, nine planner,
five reflection and eight reasoning, totaling 302,341 reported tokens. Seven
tool calls were started. The plan-budget correction did not prevent exhaustion
by actual additions; the unresolved progress/phase handling and evidence
projection still require investigation. This is not a full-chain pass. Isolated
logs and result are under /tmp/agent-luna-orchestration123-l49etfko; no source or
production services were changed for this test.

## Replay information through bounded observations

The shared observation projection did not prioritize replay recipes and could
render a nonempty array as empty at its depth limit. Receipt references,
debug_replay and reproduction now receive priority. projection_omitted_items
records counts for array items excluded from a retained array field, preserving
its original indexing and distinguishing omitted content from observed emptiness.

The adapter regression passes a real failure-summary result through the shared
projection and verifies the scoped debug receipt; a depth-boundary fixture
verifies explicit omission counts. Context management, tool rounds and adapter
CTests passed (3/3), after correcting the depth of the new test fixture. The
daemon rebuilt with ccache and eight threads.

A fresh isolated Luna run took 44.28 seconds and reported 230,005 tokens across
15 successful model calls. The persisted Cozo observation retained debug_replay,
its correct receipt_ref and requires_retained_binary=false. It explicitly marked
six omitted observation entries and three omitted artifacts. This verifies the
previously missing producer-to-persisted-observation path in the model run.
Luna launched debug.start and read threads, then terminated the session before
attempting stack inspection. That inspection failed because the session was
closed; attempted repair then hit the same-failed-arguments guard. No full-chain
pass or calculation-variable inspection is claimed. This local result supports
that the replay projection reached the model; it does not establish a general
behavioral improvement from one run. The next issue concerns session lifecycle
ordering and stale downstream actions, not the original missing replay field.

Disposable evidence: /tmp/agent-luna-replayprojection-t86u9m0h, including exported
Cozo plans and budget-analysis.json. Build/test logs:
/tmp/observation-replay-build.log, /tmp/observation-replay-tests-final.log.
The isolated services were shut down; no installed-agent replacement or push.
