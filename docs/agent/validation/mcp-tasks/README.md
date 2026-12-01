# MCP Tasks verification

## Sweep A: dispatcher admission

Built `llama-agent-daemon-dispatcher-smoke` with ccache and ran it successfully on 2026-12-01 without a model. The fixture now also verifies asynchronous submission, completion identity, and rejection before queue admission when the durable-binding callback fails.

The synchronous `execute` method waits on the same completion handle returned by `submit`. Lifecycle, cancellation and FlyDelta submission keep their existing paths. No additional execution lane was introduced.

## Sweep B: owned task records and persistence

Built and passed `test-agent-mcp-tasks` with Cozo enabled. The same ownership, terminal-result, cancellation-intent, restart and TTL contracts run against a fault-injected memory fixture and the real Cozo adapter. The test verifies admission failure before execution, deferred completion on persistence failure without re-execution, completed tool errors versus protocol failures, late cancellation, cross-project denial, interrupted resident work after restart, terminal cleanup and stale-revision rejection.

Tasks use the host-private `agent_host_tasks` relation in the configured data database. They are not datasets or graph/memory entries. One daemon owns each database task lane; cluster failover and automatic job replay are not implemented. A single housekeeping observer follows existing external operations; it does not execute agent commands. The old generic-tool worker entry point remains bounded legacy compatibility.
