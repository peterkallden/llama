# Development diagnosis, repair and DAP debugging

The existing development methods own the repair loop. Compiler normalization, execution receipts and DAP provide evidence; none chooses a repair, declares a root cause or promotes knowledge automatically.

## Repair loop

1. Preserve the observed failure and its source-bound execution receipt. Reproduce when useful and authorized.
2. Use `diagnostics.failure_summary` to inspect the compiler/test evidence and compare a previous receipt. Its `current.reproduction` is an argument recipe for the existing build/test tools, not execution permission or binary replay.
3. Investigate competing explanations through source, contracts and, when needed, bounded runtime observations. Use DAP only when it can answer a concrete question that logs/source have not answered.
4. Apply an authorized patch, capture the new complete snapshot and rerun the same focused reproduction with that new snapshot. Preserve the original receipt.
5. Select and run relevant broader regression tests. Report the focused reproduction and regression checks separately, including changes in configuration/environment and unrun work.

These are method instructions in starter v62, not mandatory C++ routing states. Reuse adequate existing evidence; do not repeat already satisfied phases or infer successful repair from absent error text. Test command success without discovered tests remains insufficient.

## Debug family, blueprint and workflow continuation

The `debug` family describes scoped, interactive sandbox DAP investigation. `diagnostics` remains the family for compiler/test summaries and postmortem crash evidence. These are separate tool families with explicit per-tool capabilities; registering a workflow does not bypass tool policy or install a debug adapter.

Starter v62 adds `development-debug-v1`, bound to `workflow://development/debug@v1`. The graph discovers configured adapters, offers bounded manifest/source reads when needed, starts a retained reproduction, reads status, lets the model choose a bounded observation or control action, reads status again, and explicitly terminates. Inspect, breakpoint, pause, continue and step choices each have at most eight uses; ordinary plan/tool/time budgets still apply. The session ID is host-bound from the successful start observation. Stop generations and references must come from the latest debugger observations. An interrupted or failed graph may not reach explicit termination; the existing session/container expiry remains the cleanup backstop.

The `development-failure-diagnosis-v1` blueprint binds `workflow://development/failure-diagnosis@v1`, which reads a retained execution receipt with `diagnostics.failure_summary`. Its optional `continuation_links` entry offers the debug workflow and binds `current.receipt_ref` to `start-session.receipt_ref`, with at most one handoff. The model still supplies the configured adapter and observed generated program. If preparation cannot establish these inputs, the graph can finish as `debug_unavailable` without starting a session. Missing debugging capability leaves the summary useful and does not turn a compile failure into a forced debug session.

Workflow composition supports one-way continuation and a bounded host-owned call/return. The failure-diagnosis link to debug is a call: its existing argument binding carries the retained receipt, while the plan store saves the caller route, workflow revision, capability envelope and procedure references before entering debug. A terminal debug graph returns to that saved route; a model proposal cannot forge the return. The same plan and remaining execution budget are used throughout, and the continuation record prevents repeating the call after return or resume. This does not make every development request enter debug: the optional link still competes with finishing, and missing debugging capability leaves the failure summary available. The continuation requires a successful structured summary observation, even though the summarized execution failed. Raw failed build/test observations are not incorrectly treated as successful handoff evidence.

After debugging, retain observations in the existing plan/evidence flow. The outer development method decides whether an authorized patch and fresh-source verification are needed. Closing a debug session is not a passed test or a completed repair.

See [execution failure evidence and crash receipts](development-execution-evidence.md) for stable comparison signatures, full-log links and postmortem artifact handling.

## Compiler diagnostics

`diagnostics.compile` accepts its existing bounded `output` string. It detects Cargo/rustc JSON lines, SARIF documents and text diagnostics. `compiler-diagnostics.v1` keeps the legacy diagnostics/count fields and adds producer information, codes, locations, related messages and suggestions where the format supplies them.

- Rust preserves primary/secondary spans, child messages, suggested edits and Unicode-scalar position semantics. The lifecycle driver requests Cargo JSON for compilation.
- SARIF preserves source locations, related locations and fixes. The .NET lifecycle build requests SARIF 2.1 using ErrorLog. Text fallback distinguishes CS diagnostics from MSBuild MSB failures.
- GCC/MSVC-style text remains supported. Unknown text is not proof of success. All parsing is bounded and completeness is explicitly false.

The exact bounded execution report remains retained. Full compiler logs and SARIF files remain in the disposable workspace; this first version does not publish arbitrarily large logs as separate resources. Compiler suggestions are candidates, never automatically applied patches. Failure summaries unpack lifecycle stage output instead of treating an escaped JSON report as a compiler log. Zero failure/error summary counters are not failures. Structured diagnostic excerpts and output tails remain incomplete, particularly for very large or multi-project builds.

Primary format references: [rustc JSON](https://doc.rust-lang.org/rustc/json.html), [C# ErrorLog](https://learn.microsoft.com/en-us/dotnet/csharp/language-reference/compiler-options/errors-warnings#errorlog).

## DAP ownership and integration

The common tool catalog declares four tools. Native adapters validate arguments and preserve host review. The source binding supplies the selected source and sandbox configuration. `agent-sandbox-assembly` routes debug starts through the same reviewed workspace materialization and resource authorization as builds. A separate runtime adapter owns the persistent DAP process, reusing the container argv builder and existing Content-Length JSON framing.

Most debug logic lives in `tools/agent/debug/`; normal sandbox execution retains its batch behavior. There is no debugger database, shell tool, second planner or language-specific workflow engine.

| Tool | Purpose |
| --- | --- |
| `debug.start` | Read a retained lifecycle receipt, rebuild its immutable snapshot, select a configured adapter and launch a generated program. |
| `debug.inspect` | Read status, threads, stack, scopes and variables. |
| `debug.breakpoints` | Replace source-line breakpoints for one source-relative file. Check the adapter's verified response. |
| `debug.control` | Pause, continue, step over/in/out or terminate. |

Start takes `receipt_ref`, a host-configured `adapter` ID, and `program` relative to the generated lifecycle tree, for example `build/app`, `target/debug/app` or `source/bin/Debug/net8.0/App.dll`. Program arguments and initial source-line breakpoints are bounded. The source-relative manifest, preset/configuration and snapshot come from the retained receipt. Debug preparation runs configuration and compilation only, so a hanging/failing test cannot block entry to the debugger. Its build-only report does not claim that tests passed. It is a rebuild with current host capabilities, not a claim that the original binary/image has been replayed bit for bit.

Read `development.discover.debug` for configured adapter IDs and backend support; configuration does not prove installation. A successful start returns an opaque session ID, adapter capabilities, state and stop generation. Read status until stopped, request threads, select an issued thread for its stack, select an issued frame for scopes, and select an issued variables reference for values. Send the current `stop_generation` with stopped-state operations. References are rejected after execution resumes; do not cache them across stops.

Sessions are bound to namespace, project, caller session and selected source. They survive planning slices, not daemon restart. There are at most four sessions per host process and a maximum ten-minute lifetime, further bounded by execution policy. The host reaps expired sessions and removes containers. A container-side deadline also bounds execution if the client/daemon disappears. Always terminate when the investigation is finished.

The first transport implementation supports Docker-compatible engines on Linux. Other execution backends report unavailable rather than launching a host debugger. No host attach, arbitrary DAP requests, debugger console, expression evaluation, assignments, memory writes, reverse terminal execution or conditional breakpoint expressions are exposed. Managed and native variable rendering remain adapter-defined and may perform runtime inspection; do not describe all rendering as semantically side-effect-free.

`debug.start`, `debug.control` and `debug.breakpoints` use existing allow/ask/deny operation reviews. Start review binds the configured argv, image, scope, snapshot and resource limits. A continuation command binds its session/reference/generation arguments and current caller policy. Tool availability and adapter capability are independent of approval. Inspect does not grant execution authority.

## Local adapter image

`docker/agent/local-debug.Dockerfile` extends the existing local SDK image. It installs LLDB-DAP 18 for native C++/Rust and a version/SHA-256-pinned netcoredbg archive for managed .NET. The example is Linux amd64; change the recipe deliberately for another architecture. Network acquisition happens only while building the image.

```sh
podman build -f docker/agent/local-debug.Dockerfile -t localhost/llama-agent-dev:lifecycle-debug .
python3 scripts/agent-dap-smoke.py --client build-agent-cpu-luna/bin/test-agent-dap --output /tmp/agent-dap-smoke
```

Configure the existing developer-build execution class to use that image and add shared adapter definitions:

```json
{
  "debug_adapters": {
    "native": {"program": "/usr/bin/lldb-dap-18", "arguments": [], "launch_options": {"initCommands": ["settings set target.disable-aslr false"]}},
    "managed": {"program": "/opt/llama-agent/debug/netcoredbg/netcoredbg", "arguments": ["--interpreter=vscode"]}
  }
}
```

This object belongs under `sandbox`, alongside shared lifecycle targets. It is an operator SDK capability, not a per-project executable allowlist. Project source registration and per-run manifest selection remain unchanged. CoreCLR debugging is supplied by [netcoredbg](https://github.com/Samsung/netcoredbg); native DAP is supplied by [LLDB-DAP](https://lldb.llvm.org/use/lldbdap.html).

## Verification

The deterministic DAP CTest checks initialization ordering, breakpoint responses, scoped/stop-bound references, variable inspection, stepping, explicit close and inaccessible closed sessions using a protocol fixture. The standalone functional smoke repeats breakpoint/local-variable/step/cleanup checks with real C++, Rust and C# programs in the locked image. These tests are separate from compiler/parser contracts, workflow blueprint checks and model behavior evaluations.

Adapter-specific launch options are bounded operator configuration. The validated program, cwd and program arguments override these options. LLDB-DAP 18 only adds the disable-ASLR flag when requested; setting disableASLR=false does not clear an inherited target default. The shown init command changes that default before target creation, leaving ASLR enabled under the default container syscall policy; no additional ptrace capability or relaxed seccomp profile is required by this example.

The version-specific flag behavior is visible in [LLVM 18 LaunchProcess](https://github.com/llvm/llvm-project/blob/release/18.x/lldb/tools/lldb-dap/lldb-dap.cpp).


The authenticated integration smoke uses web project/source setup and the normal daemon execution transport. It also checks that the generic web tool endpoint remains read-only:

```sh
python3 scripts/agent-debug-web-smoke.py --daemon build-agent-cpu-luna/bin/llama-agent-daemon --web build-agent-cpu-luna/bin/llama-agent-web --output /tmp/agent-debug-web
```

[Validation results and limits](validation/development-debug/README.md) distinguish parser contracts, real adapter mechanics, authenticated repair integration and model behavior.

### Inspection classification and paused sessions

`debug.inspect` is registered consistently as a local read, without an operation
review gate. Session scope, issued references and stop-generation checks still
apply in the debug service. Start, breakpoint mutation and execution control
retain their existing review gates. Adapter-defined variable renderers remain a
limitation; inspection is not arbitrary expression evaluation or host attach.

DAP state `stopped` means execution is paused for inspection, not that the
session has terminated. Inspect issued threads/frames/scopes before variables,
and end an active session with `debug.control` action `terminate`.

Inspection requires the current `stop_generation` except for `status`.
For `stack`, `reference` is the thread ID returned by `threads`; for `scopes`,
it is the frame ID returned by `stack`; for `variables`, it is a
`variablesReference` returned by `scopes`. Continue/step control uses an issued
thread ID and current generation. Missing conditional fields are argument
validation failures, not backend execution failures. Issued-reference and
staleness validation still occurs in the debug service.

The current pause metadata is exposed as `stop` independently of the consumable
DAP event list. Status reads retain the bounded stop reason/description until
resume or termination. An initial launch can stop in the loader before source
entry; this is not evidence that the requested source breakpoint was reached.
Starter v65 makes this distinction explicit and asks the model to reuse
same-generation inspections, continue to the requested bound breakpoint where
appropriate, or terminate with a concrete limitation.

The v65 debug graph reuses the current state/generation returned by inspection
and breakpoint updates directly at the next model decision. Continue/pause/step
operations still pass through status observation because execution can advance
asynchronously. This removes redundant reads without increasing storage or
execution budgets, bypassing generation checks, or inferring that inspection
advanced the program.

Starter v66 routes a finish request through `review-debug-completion` before
`close-session`. The existing bounded model-choice contract reviews requested
observations against retained evidence and selects further inspection, sufficient
completion, or a concrete bounded limitation. The session remains open while
inspection continues. This is a task-dependent evidence decision, not a fixed
requirement to read variables for every debug task. Final response reflection
still checks the reported outcome after cleanup.

Workflow continuation decisions now receive the existing tool-observation
projection with a 4096-character budget beside the current observation. This
reuses the plan's retained evidence rather than creating a separate evidence
store. Truncated context is incomplete evidence; it does not prove a task is
complete. Existing reference generations, operation reviews, and execution
budgets continue to apply.

`debug.inspect` opts into `x-agent-read-reuse` for threads, stack, scopes and
variables when `stop_generation` is supplied. Within the current route, an
identical successful read is reusable until an intervening mutation. Status
is excluded because a running program may stop asynchronously. Changed
arguments, generations, failed reads and incomplete results remain eligible.
Argument generation receives one bounded correction when it proposes an
already covered read, before the existing workflow reconsideration applies.

The existing observation renderer omits repeated debug capabilities and event
lists from its compact view. Session identity, current stop reason/generation,
response data, limitations and evidence references remain available; the raw
stored observation remains unchanged.

Reference binding migration starts at the existing workflow argument materializer.
For an explicitly selected debug session, it binds the stop generation from the
latest usable, untruncated observation of that same session. A conflicting fixed
generation is rejected. This binding supplies identity only; it does not select
an observation action or a thread/frame. Backend generation checks remain
necessary because execution can advance after planning.

Receipt provenance and issued selection handles extend this binding chain to
threads, frames and variable scopes. Unique candidates can be bound by the
host; ambiguous candidates require model selection through issued handles.
Existing argument bindings and model/execution projections carry the identities
without a second reference store or selection of unrelated historical receipts.

The debug-start workflow materializer binds `receipt_ref` directly from its
causal `development.build` observation (`result.receipt_uri`) or selected
`diagnostics.failure_summary` observation (`result.current.receipt_ref`). A failed
lifecycle result may carry a valid retained receipt. Truncated results do not
supply an inferred binding. A conflicting fixed receipt is rejected; no scan of
unrelated historical receipts is used. Receipt access and source identity remain
validated by the execution provider.

Issued DAP references now carry `target` handles in thread, stack-frame, scope
and nested-variable responses. A handle includes session identity, stop
generation and reference kind in its fingerprint; the service resolves it only
against references issued in that live session. Resume invalidates the issued
sets. No separate handle database is used. Model tool schemas accept the target
handle as `reference`; canonical execution keeps numeric compatibility for
existing clients. Omission binds the sole issued candidate of the required
kind, and ambiguity requires explicit selection. Zero variable references remain
non-expandable. Session/generation validation still runs at execution time.

The Codex audit example includes the debug family and a native lldb-dap profile
in the existing Podman development image. Debug start/control/breakpoint changes
use `ask`; exposing a name does not override review or provide a source receipt.
The configured image must exist locally. Inspections retain read policy and
session/reference scope validation.

Starter v69 separates task preparation from the retained-receipt debug graph.
The development-debug-v1 method uses reviewed reproduction, inspection and
closure phases, so a fresh configure/build/test request is not forced into a
graph whose launch requires an existing receipt. The development/debug graph
and the failure-diagnosis continuation link remain available for retained
reproductions. No receipt is invented and no missing prerequisite is treated
as execution authority. Phase planning uses the existing method runtime.
A reflected method replan carries an unambiguous complete repository.snapshot
result through the existing development.build source_snapshot_ref binding.
Only successful owned plan observations qualify. Multiple snapshots, incomplete
captures and an existing explicit snapshot binding are not replaced. This
avoids carrying planner-local aliases across plans; execution still verifies
resource scope and source identity.
Method replanning also carries the sole open debug session through existing
argument bindings for inspect/control/breakpoints. Its latest successful state
supplies generation while stopped. Closed sessions are excluded and multiple
open sessions require explicit selection; explicit host bindings are preserved.
This covers method phases as well as the fixed workflow argument materializer.


Starter v71 adds `development-debug-inspection-v1`, bound to the existing debug
graph, for retained execution receipts. The broader `development-debug-v1`
method can still establish a reproduction first. Continuation route compilation
needs the bound inspection blueprint: installing the graph alone does not make
it a selectable target. The package contract checks both graph routes and
preserves diagnosis when debugging is unavailable.
