# MCP Tasks verification

## Sweep A: dispatcher admission

Built `llama-agent-daemon-dispatcher-smoke` with ccache and ran it successfully on 2026-12-01 without a model. The fixture now also verifies asynchronous submission, completion identity, and rejection before queue admission when the durable-binding callback fails.

The synchronous `execute` method waits on the same completion handle returned by `submit`. Lifecycle, cancellation and FlyDelta submission keep their existing paths. No additional execution lane was introduced.

## Sweep B: owned task records and persistence

Built and passed `test-agent-mcp-tasks` with Cozo enabled. The same ownership, terminal-result, cancellation-intent, restart and TTL contracts run against a fault-injected memory fixture and the real Cozo adapter. The test verifies admission failure before execution, deferred completion on persistence failure without re-execution, completed tool errors versus protocol failures, late cancellation, cross-project denial, interrupted resident work after restart, terminal cleanup and stale-revision rejection.

Tasks use the host-private `agent_host_tasks` relation in the configured data database. They are not datasets or graph/memory entries. One daemon owns each database task lane; cluster failover and automatic job replay are not implemented. A single housekeeping observer follows existing external operations; it does not execute agent commands. The old generic-tool worker entry point remains bounded legacy compatibility.

## Sweep C: daemon protocol projection and admission

Built the daemon, shared MCP server, dispatcher smoke and task/dual-era contracts with ccache. The final regression run passes the task ownership/wire tests, legacy and modern protocol contracts, HTTP inbound dispatcher tests and session-manager tests. The dispatcher smoke also passes admission rejection, callback-exception completion and execution of another turn on the same session after that exception; see `dispatcher-exceptions-smoke.txt`.

The daemon uses one validated command builder for synchronous and asynchronous agent operations. Modern `tasks/get/update/cancel` and legacy projections share current ownership checks and the same durable outcomes. Per-request capabilities, task routing headers, completed tool errors and protocol failures retain their distinct meanings. Early cancellation is preserved even if it arrives after persistence but before observer attachment. Runtime callback exceptions now release the session lane and queued waiters instead of leaving later work blocked.

## Sweep D: stdio forwarding and transport verification

The final focused CTest run passed **11/11**, and the dispatcher smoke passed separately. See `final-ctest.txt`, `dispatcher-exceptions-smoke.txt` and `http-stdio-smoke.json`. Targets were built with ccache in `build-agent-cpu-luna`, eight build jobs, CPU/Cozo enabled. This was an isolated test environment; no production restart or binary replacement was performed.

Coverage includes Tasks and dual-era contracts, Skills projection and transport regression, MCP Apps, runtime session management, legacy stdio server and HTTP client behavior, inbound dispatcher behavior, and daemon configuration. The new transport CTest covers real daemon admission, project denial, per-request capability and routing-header checks, legacy task/result/list, cancellation/completion ordering, stdio disconnect/reconnect, terminal Cozo recovery, and a legacy stdio session surviving daemon restart. A controlled local inference endpoint verifies active cancellation and interruption recovery without replay. It uses canned responses, not a model.

The existing daemon configuration smoke initially failed at `code.inspect`: its watcher fixture requested a project without an approved source. The fixture now binds its repository namespace/project and an explicit empty compilation database through the existing source-approval path. Its original watcher-change, retained-provider and refresh assertions pass. Production source authorization was not relaxed.

## Real Luna inference

Two separate isolated runs used the existing Luna model configuration and credential environment reference. Only model definitions were copied; stores were temporary, and the repository workflow library was loaded for this test. No credential value is included in these artifacts.

- `luna-readiness-result.json`: research-requested `delegate_task` completed with `isError: false` and response `Ready.`; its stored result survived daemon/Cozo restart and was readable through fresh stdio clients.
- `luna-calculator-result.json`: a research-requested assignment asking for two arithmetic calculations completed with the correct result, 3983, and survived the same restart/read checks.

These demonstrate actual model inference, task completion and durable cross-transport retrieval. They do **not** prove a multi-phase research workflow: both traces report a `plan` phase, an empty plan ID and no verified tool calls. The calculator response says it used a calculator, but there is no tool receipt supporting that statement. No model-quality or workflow-effectiveness claim is made. Input-required workflows, subscription delivery, clustered ownership and automatic replay remain outside this implementation.
