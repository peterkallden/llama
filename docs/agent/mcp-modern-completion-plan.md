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

### Combined interaction and streaming delivery: verified

Code commit `996f77181c5d60b973540cfca101497f3f094c66` integrates the saved-plan suspension boundary, shared form state, durable Task response acceptance, direct MRTR, outgoing form/Task continuation, and HTTP/stdio subscriptions. These responsibilities were verified together because the final input path crosses the runtime, Task owner and both transports.

A suspended slice preserves its plan and remaining tool/execution/revision/review allowances, releases dispatcher/inference capacity, and reserves its unfinished input-bound step against unrelated assignments. Resume validates the original turn and exact plan revision at the resident boundary. Form responses are persisted before scheduling; partial, duplicate, stale and cross-project replies are covered. Remote question keys are opaque per assignment/exchange, and eventual Task update consistency does not repeat the original call or an answered question.

Subscriptions use a bounded, coalescing projection over existing authorized canonical readers rather than another event log. This is a deliberate adjustment to the original event-queue proposal: it avoids dispatcher/Task-persistence lock inversion, publishes only committed Task state, supports explicit filters and current-state resynchronization, and makes no internal-cursor replay promise. The client transports add streaming and stdio demultiplexing without holding ordinary request locks for a listener. Modern Apps metadata additionally requires an actual resource reader.

The full model-free verification passed **22/22 CTests** with no skips. Both legacy stdio exit smokes passed ten additional repetitions each after a confirmed child-reaping/borrowed-stdin double-close was corrected. The resident/session smoke explicitly verifies capacity release, admission of another assignment, same-plan continuation, wrong-turn denial and stale-version denial. [Verification artifacts and source hashes](validation/mcp-modern/README.md) distinguish component, transport and restart evidence from real-model behavior.

Delivery boundaries remain explicit: the first structured producer is an external MCP form request in the saved-plan tool loop. Native clarification conversion, pre-plan/research-runner suspension, a new web interaction endpoint/UI, URL elicitation, and a general nonblocking remote-job scheduler are not completed by this delivery. The core contract is reusable by those consumers; no parallel web interaction store was added. Ordinary working remote Tasks still use the existing tool worker until completion or an input yield. These follow-on items must not be inferred from the passing adapter tests. Only local commits were created; no push, installation or production restart was performed.
