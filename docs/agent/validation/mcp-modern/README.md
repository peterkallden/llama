# Modern MCP verification

Verified on 2026-12-02 using the CPU/Cozo build, ccache in `~/ccache`, and eight build threads. The source commit and hashes of changed code/tests are in [manifest.json](manifest.json). No installed service was restarted and nothing was pushed.

## Results

- [22/22 CTests passed](delivery-ctest.txt), with no failures or skips. This includes legacy/modern protocol contracts, Apps, Skills, durable Tasks, real HTTP/stdio transport fixtures, outgoing clients, input state, partial replies, the common runtime loop and session-driver checks.
- [Twenty additional stdio runs passed](stdio-repeat.txt): ten repetitions each of the client and server exit smokes after correcting subprocess reaping/borrowed-stdin ownership.
- [Resident/session-driver evidence](resident-smoke.txt) includes `resident_input_plan=explicit_same_plan_wrong_turn_stale_version` and `input_suspension=released_capacity_next_assignment_completed`.

The full build logs for this run remain in `/tmp/mcp-modern-final-build.log`, `/tmp/mcp-modern-resident-verified-build.log`, and `/tmp/mcp-modern-delivery-build.log`. Earlier failing diagnostics are not represented as passes: the legacy stdio tests exposed a double-close, fixed by synchronizing child liveness/reaping with writers and teardown and updating the borrowed stdin pointer. The resident boundary also needed an explicit validated continuation in place of its unconditional new-turn plan reset. Both corrections are covered by the final checks.

## Reproduction

Configure the existing CPU/Cozo build and build the affected test, smoke, stdio-server and daemon targets with `CCACHE_DIR="$HOME/ccache"` and `-j8`. Then run:

```sh
ctest --test-dir build-agent-cpu-luna \
  -R 'mcp|^test-agent-(interaction|loop)$|^llama-agent-runtime-session-manager-ctest$' \
  --output-on-failure
ctest --test-dir build-agent-cpu-luna \
  -R '^llama-agent-mcp-stdio-(client|server)-ctest$' \
  --repeat until-fail:10 --output-on-failure
```

## What these checks establish

The common runtime fixture preserves the plan without another planner invocation and executes a counted side effect once after validated input. An unrelated assignment cannot resume its reserved pending step. Task-store tests cover persistence before resumption, partial replies, duplicate/unknown replies, scope denial and faulted storage. Peer tests cover opaque question keys and eventual Task update consistency without replaying the initial tool call.

The transport fixture exercises direct HTTP MRTR and HTTP/stdio Task input. In the same fixture, subscriptions acknowledge first, ordinary tool discovery runs while listening, and a complete Task notification arrives after resumption. A burst stdio fixture verifies bounded slow-consumer handling without breaking unrelated RPC. Existing Cozo restart/ownership and Skills isolation smokes remain green.

These are model-free correctness/integration checks, composed across the actual protocol adapters, stores, common runtime and resident/session boundaries. They are not a single real-model end-to-end agent run, Luna/Qwen quality evidence, or proof of arbitrary native workflow clarification. The first structured producer remains an external MCP form request in the saved-plan tool loop. Pre-plan/research-runner suspension, native clarification conversion, a new web dialog/endpoint, URL elicitation and a general nonblocking remote-job scheduler remain outside this adapter delivery; see [the exact scope](../../mcp-interactions.md).
