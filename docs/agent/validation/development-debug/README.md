# Development diagnosis and DAP validation

Date: 2026-12-11. CPU/Cozo/ccache build, eight build threads. No production service restart, host SDK installation or model inference is part of this validation.

## Compiler diagnostics and method contracts

The adapter CTest covers rustc/Cargo JSON codes, primary spans, suggestions and child messages; SARIF C# records; C# text versus MSBuild errors; zero counters in successful Rust/.NET/CTest summaries; and a genuine failure named `Test case 0`. Text matching is explicitly incomplete, not a root-cause classifier.

The three existing lifecycle functional CTests run real compilers. Their failing-compilation fixtures now assert that Rust compiler-message JSON and C# SARIF are captured. Configuration, build and test failure propagation remain covered. Source-relative unit identity and normal three-stage lifecycle behavior remain intact.

Starter v61 describes reproduce, investigate, patch, focused verification and broader regression selection using the existing methods. The failure-summary CTest checks a source-bound replay argument recipe without execution authority. No new workflow engine or persistent repair store was introduced.

## DAP contracts and real adapters

The deterministic DAP CTest exercises initialization/configuration ordering, source breakpoints, thread/frame/variables handles, step generations, cross-scope rejection, stale-reference rejection, closed sessions, malformed protocol output and an adapter that exits. It also checks that a silent batch process times out: asynchronous pipe mode alone was blocking on Linux, so the existing no-wait option is now used by both batch Docker execution and DAP transport.

Real sandbox smokes pass for C++, Rust and C# (`cmake-dap.json`, `cargo-dap.json`, `dotnet-dap.json`). Each starts an actual debugger, binds a source breakpoint, reads `left = 2`, steps, rejects an old stop reference and explicitly closes the session/container. Each also checks that debug preparation runs configuration/build only, without rerunning tests that could hang. These are mechanics tests, not evidence that a model chooses good breakpoints or diagnoses a bug autonomously.

Image: `localhost/llama-agent-dev:lifecycle-debug`, ID `9f6bd06f82c56a367a63ac11076be1c6a43cdb95ac373e0a3ec2d14175c31ff1`. Native adapter: Ubuntu LLDB-DAP 18. Managed adapter: official netcoredbg release 3.2.0-1092, with archive SHA-256 verified by the Dockerfile; its version command reports 3.2.0-1 / 9744e1f. Execution keeps network disabled, a read-only root/source, noexec temporary storage and bounded CPU/memory/process resources. No ptrace capability or seccomp relaxation was added.

LLDB 18's inherited disable-ASLR flag required a host launch option setting the target default before creation. `disableASLR=false` alone did not clear it. The adaptation is operator configuration, not a model command or a special workflow route.

## Authenticated integration and repair

`web-daemon-repair.json` and `repair-evidence.json` record a real Cozo-backed source registration, immutable snapshot, failed addition test, receipt-derived DAP start, breakpoint/local-variable observation, close, and a passing rerun against a changed snapshot. The test operator changes the disposable fixture's subtraction into addition; no model authors or verifies that repair.

Web project/chat/source setup and read tools use the first-party HTTP API. The generic `/api/v1/tools/call` intentionally remains read-only and rejects the attempted build (422). Execution uses the existing authenticated JSONL daemon transport, including its separate authentication handshake and transport-owned write ceiling. The test does not loosen that boundary or self-assert private caller authority. The model endpoint is unused.

Native adapter contracts verify allow/deny and rejection of ask without a resumable first-party review state; no disallowed command reaches the debug provider. Existing generic first-party review handling is reused. A new interactive debug approval through the UI and a Luna-driven debug investigation were not run.

## Initial failures and final checks

The first DAP fixture exposed the blocking pipe-read flag issue. A subsequent real native launch exposed LLDB's inherited ASLR setting. Both were corrected at their responsible seams.

`initial-ctest.txt` retains two failures from older project-source/MCP test executables after the C++ bindings structure changed. GDB stopped in `common_native_tool_bindings::~common_native_tool_bindings`; recompiling those executables against the matching libraries removed both failures. Deploy matching executable/library sets rather than individual changed libraries.

The final focused CTest report is `ctest.txt`. All ten checks pass with no skips, including compiler/tool contracts, starter methods, compact observations, project-source isolation, DAP, MCP config/policy and the three lifecycle functional tests. Real DAP smokes and the authenticated integration pass separately. No debug containers remain after validation.

Repeat with the commands in [the diagnosis/debugging guide](../../development-debug.md). The debug image extends the existing local SDK base, so the image chain still depends on that local parent. No host configuration or production daemon was switched to the new image.

The compiler and repair-method slices are local commits `a433f6b9e8` and `9097d02cac`. Reports describe the complete verified implementation, not separate clean-checkout benchmark runs at each intermediate commit.

## Starter v62: debug workflow integration

The existing continuation implementation was traced through package parsing, route compilation, continuation selection and graph replay. No workflow-composition capability had been removed: `continuation_links` already connect declared terminal outcomes to revision-bound target workflows with scoped argument bindings. The previous description had confused this capability with an arbitrary nested call/return stack.

This increment adds explicit `debug.*` capability bindings and a family description, plus dedicated failure-diagnosis and debug blueprints/workflows. The successful failure-summary observation supplies `current.receipt_ref` to the optional debugger continuation. Debug preparation discovers configured adapters and permits bounded source reads; unavailable prerequisites can end preparation without launching. Running sessions use a host-bound session ID, bounded model-selected observations/control and explicit termination.

The focused validation covers package import/roundtrip, continuation binding metadata, actual route eligibility (including unavailable debug capability), all declared debugger observation/control branches, explicit close and no-adapter completion. Existing workflow recovery and DAP fixtures remain separate checks. This is model-free integration evidence; neither a Luna run of the new method nor a fresh real-adapter smoke is claimed here. The real-adapter and authenticated integration results above predate this declarative-method increment.

Builds use the existing ccache-enabled `build-agent-cpu-luna` directory and `-j8`. Repeat the focused checks with:

```sh
ctest --test-dir build-agent-cpu-luna \
  -R '^(test-agent-bootstrap|test-tool-family-index|test-tool-catalog|test-agent-workflow-recovery|test-agent-dap|test-agent-flexible-workflow-.*)$' \
  --output-on-failure
```

Final result: **10/10 CTests passed, no skips**; see [workflow-ctest.txt](workflow-ctest.txt). Initial fixture failures were an outdated package-size assertion, a graph-negative test retaining unrelated continuation links, an uninitialized test catalog, and counting the general planning route as a workflow route. These were corrected in the test fixtures; the workflow continuation runtime was unchanged.
