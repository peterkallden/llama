# MCP Tasks

An external Task represents one agent assignment. Planning, blueprint selection, procedures, workflows, reflection and research remain inside the existing runtime. A plan step is not a separate MCP Task. Reading a Skill never starts a Task.

## Supported surfaces

The daemon serves modern `2026-07-28` Tasks and legacy `2025-11-25` Tasks from the same owned records. Older synchronous MCP clients keep their existing behavior. Modern clients declare `io.modelcontextprotocol/tasks` in each request's capabilities. Eligible agent operations (`delegate_task`, `summarize`, `review_plan`) then return a durable task handle. Without that declaration, their synchronous path remains available.

Modern methods are `tasks/get`, `tasks/update`, and `tasks/cancel`. `tasks/get` includes the final result or JSON-RPC error. Modern `tasks/list` and `tasks/result` are not implemented; legacy clients retain those methods. Negotiated external form requests can produce `input_required`; `tasks/update` validates and durably accepts replies before continuation, and ignores unknown/already-satisfied keys. It does not expose arbitrary plan editing. Modern subscriptions deliver committed detailed Task states. No new workflow-start tool is introduced. See [interactions and subscriptions](mcp-interactions.md) for the exact producer and runtime boundaries.

The contract follows the [Tasks extension specification](https://tasks.extensions.modelcontextprotocol.io/specification/2026-07-28/tasks). Task creation is server-directed, not a modern `params.task` option. HTTP task-control requests use `Mcp-Name` equal to `params.taskId`, alongside the normal protocol/method headers. Existing header validation and encoding rules still apply.

## Daemon setup and modern HTTP requests

Enable the existing agent surface (`--http-agent-tools` or
`mcp.inbound.agent_tools: true`) and configure durable data storage. For example,
merge this fragment into the daemon host configuration, alongside its model,
inbound authentication and listener settings:

```json
{
  "stores": {
    "data": {"backend": "cozo", "path": "./state/agent-data.cozo"}
  },
  "mcp": {
    "inbound": {"agent_tools": true}
  }
}
```

This is a fragment, not a complete startup configuration. Without durable data
storage the modern Tasks extension is not advertised. The existing
[agent-to-agent example](../examples/agent-host-config-inbound-mcp-agent.json)
shows model, listener and caller-token configuration; add the data-store fragment
to enable durable modern Tasks. Keep secrets in the referenced environment.

For modern `tools/call`, send `Authorization: Bearer ...`,
`Content-Type: application/json`, `MCP-Protocol-Version: 2026-07-28`,
`Mcp-Method: tools/call` and `Mcp-Name: delegate_task`. The body is:

```json
{
  "jsonrpc": "2.0",
  "id": 1,
  "method": "tools/call",
  "params": {
    "_meta": {
      "io.modelcontextprotocol/protocolVersion": "2026-07-28",
      "io.modelcontextprotocol/clientCapabilities": {
        "extensions": {"io.modelcontextprotocol/tasks": {}}
      }
    },
    "name": "delegate_task",
    "arguments": {"task": "Return a short readiness message."}
  }
}
```

Use the returned `taskId` to poll `tasks/get`, with the same `_meta` object in
`params`. Set `Mcp-Method: tasks/get` and `Mcp-Name` to that task ID. A terminal
`completed` response includes `result`; a `failed` response includes `error`.
`tasks/cancel` takes the same task ID and metadata and acknowledges cancellation
intent. Neither request uses an initialize call or `Mcp-Session-Id`.

## Admission and execution

`common_agent_daemon_dispatcher::submit` exposes the existing queue and completion future. The synchronous dispatcher waits on the same future. Under the queue admission lock, capacity is checked and the task binding is persisted before the command becomes runnable. No second agent worker, workflow engine or execution store is created.

The shared inbound command builder enforces the same arguments, caller scope, resources, delegation depth, thinking policy and host budgets for synchronous and asynchronous calls. A single housekeeping observer records completion of dispatcher operations; it does not execute them. The bounded generic-tool worker remains only for legacy compatibility.

A successful `tasks/cancel` acknowledges a durable cancellation request. The runtime confirms terminal cancellation cooperatively. A completed operation can win a race against cancellation; late cancellation does not replace its result. Cancellation during queue admission and during active inference is covered by tests. Runtime callback exceptions release their session lane and waiters before the dispatcher reports an infrastructure failure.

## Storage, ownership and restart

Modern Tasks are advertised only with the configured data store's durable task-record support. Cozo stores typed host-private records in `agent_host_tasks`; they are not datasets, graph annotations or model memory. One daemon owns each database task lane. Multi-daemon failover leases are outside this implementation.

Ownership includes authenticated caller, audience, namespace and project. Every lookup/control operation rechecks current caller policy. Unknown and unauthorized task IDs are indistinguishable externally. IDs are opaque and are not authorization tokens. Revocation of an operation does not prevent its owner from cancelling an already-admitted assignment.

Completed tool calls, including `isError: true`, have modern status `completed`; JSON-RPC/infrastructure errors have status `failed`. The legacy projection preserves its earlier tool-error status behavior. Results become terminal only after successful persistence; storage failure retries observation/persistence without executing the command again.

After daemon restart, terminal results remain readable. Previously resident work becomes an explicit interrupted-execution error and is **not replayed**. Task retention is separate from runtime deadlines: modern default retention is one hour, bounded to 24 hours, with at most 32 active tasks and 4096 retained records. Storage is bounded to 4 MiB per record and 64 MiB total. An expired active task becomes unavailable externally, requests cancellation, and is retired through the existing terminal cleanup. Polling is suggested at 250 ms by default.

## Stdio forwarding

Stdio uses the same daemon rather than opening another task database. Select an existing provider with `--task-provider task-daemon`:

```json
{
  "schema_version": 1,
  "tools": {
    "profile": "minimal",
    "providers": [{
      "type": "mcp",
      "id": "task-daemon",
      "transport": "http",
      "url": "http://127.0.0.1:8081/mcp",
      "required": true,
      "auth": {"type": "bearer", "token_env": "LLAMA_TASK_DAEMON_TOKEN"},
      "allowed_tools": ["delegate_task", "summarize", "review_plan"]
    }]
  }
}
```

Save the provider configuration as a host config and start the stdio process:

```sh
llama-agent-mcp-stdio-server --config task-client.json --task-provider task-daemon
```

The configured daemon must already be running. Use the same MCP request bodies
on stdio, one JSON-RPC object per line; HTTP headers are supplied by the adapter.

Keep the token outside Git. The referenced daemon credential determines the remote caller/project scope; local stdio memory/project flags do not grant remote access. The selected provider is removed from ordinary outgoing-tool registration. This narrow adapter reuses the HTTP transport; the general outgoing client now negotiates modern peers separately.

Startup probes discovery and intersects the daemon's agent operations with the provider allowlist. An unavailable optional provider leaves ordinary local tools usable and omits Tasks; a required provider fails startup. The bridge owns no tasks, results or database. New stdio processes can poll the same daemon-owned task. Legacy session recovery can retry task-control operations after daemon restart, but never resubmits `tools/call`. `--task-provider` is intentionally stdio-only; daemon HTTP serves authenticated HTTP clients directly.

## Validation

[Verification results](validation/mcp-tasks/README.md) separate model-free contracts, real HTTP/stdio restart smokes and real-model inference. Run the transport smoke without any model:

```sh
python3 scripts/agent-mcp-tasks-smoke.py build-agent-cpu-luna --output build-agent-cpu-luna/mcp-tasks-smoke
```

The missing-model arm verifies error reporting. A controlled local inference fixture verifies active cancellation and interruption recovery. Neither is evidence of model quality. An optional `--inference-config PATH` copies only the model definitions into isolated stores and loads this repository's workflow library; credentials remain environment references. It performs real inference but is still an integration smoke, not a research-quality benchmark.

## Form input and notifications

Tasks may now enter `input_required` for negotiated external MCP form requests. Validated replies are durably accepted before another runtime slice is submitted. Direct MRTR uses the same operation records. Modern subscriptions publish current committed detailed Tasks over HTTP POST/SSE or stdio. See [MCP interactions and subscriptions](mcp-interactions.md) for capability negotiation, suspension, deadlines, ownership, restart limits and validation.
