# Modern MCP completion

This work extends the existing server, clients and runtime. It does not introduce another workflow engine, skill database or agent execution queue. Local commits mark verified sweeps; production installation/restarts and pushes are excluded.

## Delivery sequence

1. Shared result classification and Apps negotiation. Preserve legacy tool results, distinguish complete/input-required/task responses, reuse the tool renderer on HTTP, advertise UI only with a resource surface, and negotiate modern UI metadata. Verify HTTP and stdio behavior and text fallback.
2. Modern outgoing discovery, resource/Skills reads and remote Tasks. Reuse transports, credentials, deadlines and allowlists. Probe before execution, preserve legacy fallback, never replay a tool call on transport failure, and never convert an intermediate response into terminal success.
3. Runtime suspension and continuation. User wait must release dispatcher and inference capacity. Keep the same assignment, plan revision, completed-step receipts and cumulative budgets. Existing checkpoints require a plan; pre-plan questions also need a valid suspension representation.
4. Shared interactions and elicitation. Project one host-owned interaction contract through direct MRTR, Task input and the web UI. Persist and validate responses before resumption; bind approvals to an already-authorized concrete action. Cover decline, duplicate/stale responses, cancellation and timeout. Daemon-restart resumption is not implied by persisting a question.
5. Modern subscriptions. Reuse the bounded event infrastructure, acknowledge accepted filters before notifications, isolate ownership, publish Task transitions only after persistence, multiplex stdio messages and add streaming reads to the existing HTTP transport. Reconnect by reading current state; do not expose internal replay cursors as an MCP guarantee.

## Invariants

- Client protocol metadata never grants host authority.
- Elicitation cannot widen project, namespace or write access.
- A paused slice is not a completed Task; repeated replies cannot repeat a side effect.
- Human wait does not reserve inference capacity or consume a dispatcher worker.
- Task retention, human-input deadline and execution budgets remain separate.
- External Skills are provenance-bearing context, not automatically installed native procedures.
- Apps keep their separate UI protocol version and existing sandbox/visibility controls.
- Legacy sessions, synchronous calls, resource readers and Apps retain their contracts.

## Verification

Use deterministic CTests and isolated HTTP/stdio fixtures before model runs. The interaction acceptance test must execute a counted side effect exactly once after a validated response while another assignment completes during the wait. Remote Task tests require typed final results and cancellation propagation. Subscription tests cover acknowledgment order, filters, backpressure, teardown and ordinary calls while listening. Model runs must provide actual tool receipts before being described as workflow proof.

Implementation progress and results are recorded per verified sweep below.

### Sweep 1: verified

Shared `agent-mcp-response` classification rejects unknown result variants and prevents Task/input-required results from being decoded as successful terminal tool results. HTTP reuses the same tool renderer as stdio after caller-policy filtering. Modern Apps metadata follows the request capability and MIME type; legacy presentation and text fallback remain available. Discovery advertises UI support only when resource callbacks exist.

Built affected MCP contracts, both servers and the daemon with ccache. Six focused CTests passed: modern classification/HTTP Apps, dual-era compatibility, Apps bridge, Tasks, Skills transport and Tasks transport. The result decoder is the first seam for the outgoing-client and interaction sweeps; those later sweeps are not yet complete.

### Sweep 2: verified

Configured outgoing HTTP and stdio clients now probe modern discovery before execution, with legacy initialization fallback only for a legacy discovery response. Direct client configurations retain their legacy default; the normal client factory enables probing. Shared metadata includes client identity, version and supported extensions. Host-only protocol reads expose resource and Skills discovery without adding a model-facing raw executor or importing external methods into the native library.

Remote Tasks are followed to a typed final tool result, preserving tool errors. Cancellation and deadlines attempt remote cancellation; intermediate input-required responses are explicit unsupported interactions until the suspension sweep is wired. Task polling currently occupies the existing tool worker, so this sweep does not claim nonblocking runtime suspension.

Five focused CTests passed: peer contracts, real HTTP/stdio peer transport fixtures, and the existing HTTP client, stdio client and tool-provider smokes. Fixtures verify a single original tool invocation, Task result retrieval, modern headers, Skills/resource reads and host-method restrictions. No model or production service was used.
