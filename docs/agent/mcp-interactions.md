# Modern MCP interactions and subscriptions

The existing server, outgoing clients, dispatcher, plan store and inference executor remain the execution path. These adapters do not introduce a workflow engine or another knowledge store. See [protocol generations and Skills](mcp-skills.md), [Tasks](mcp-tasks.md), and the [implementation/verification record](mcp-modern-completion-plan.md).

## Outgoing peers

The normal MCP client factory enables read-only `server/discover` negotiation on HTTP and stdio. A legacy method-not-found reply selects legacy initialization; a recognized modern protocol/capability error does not cause a downgrade or another tool invocation. Direct concrete client configurations retain their legacy default unless `probe_modern` is enabled. Both eras keep the registered tool validation and execution policy.

Host-only `protocol_request` supports discovery, Skills/resource reads and Task control. It does not expose a generic `tools/call` bypass to the model. External Skills are context with provenance; reading them does not import native blueprints or start a workflow.

A remote Task is followed using its original ID, preserving the final tool's `isError`. Cancellation/deadlines attempt `tasks/cancel`, without retrying the original tool call. Ordinary remote Task polling still occupies the existing tool worker until a terminal result or input suspension. This is not a general asynchronous scheduler for arbitrary remote jobs.

## Structured input

Shared host ownership, implementation status and invariants are documented in
[user interactions](user-interactions.md). The MCP names remain compatibility
facades over the existing durable operation lane.

A capable modern caller can receive form requests through either:

- an agent Task's `input_required` state and `tasks/update`; or
- direct `tools/call` MRTR: `inputRequests` and an opaque `requestState`, followed by the same method/arguments plus `inputResponses` and that exact state.

Form capability is negotiated per request. URL elicitation, sensitive-data collection and legacy server-to-client elicitation are not advertised. The first producer is an external modern MCP tool/Task asking for form input in the saved-plan tool execution loop. A pre-plan or research-runner yield without a valid continuation checkpoint fails explicitly rather than exposing a question that cannot resume. Native workflow clarification text retains its existing behavior; this change does not invent model questions or reinterpret all confirmation metadata as an approval request.

The shared host-owned `common_agent_interaction_state` validates bounded flat form schemas and replies. It supports accept, decline and cancel actions, partial replies, idempotent duplicate replies, and revision checks. External question keys are projected to assignment/exchange-specific opaque keys and translated back on retry, so late replies cannot satisfy a later question. Already-answered remote Task questions remain observations while their eventually consistent status catches up; they are not shown or sent again. Accepting a form grants no new tools, project access or write authority. Decline/cancel answers are forwarded as answers; whole-assignment cancellation remains a separate operation.

The runtime returns a **suspended slice**, without marking its pending step complete, recording a tool failure, reflecting on a failed tool or learning from a final answer. The host retains the plan identity/version, completed-step receipts and remaining execution/tool/revision budgets. Dispatcher and inference capacity are released while input is outstanding. Resume validates the same turn and unchanged saved plan at both the session-host and resident entry boundaries. A host-authored plan observation reserves the unfinished input-bound step, so automatic plan selection for another assignment cannot replay it. A changed tool catalog/profile stops continuation; write authority can only narrow.

The Task owner persists accepted replies before applying them or scheduling another dispatcher slice. The direct MRTR state refers to that same durable operation record and binds caller/audience/namespace/project, method and original argument fingerprint. Changing arguments does not start a replacement operation. Duplicate successful MRTR retries return the retained result. Human wait is excluded from the remaining compute deadline; Task retention remains its own bound.

The state retains required provider lifetimes during suspension (including a stdio subprocess). Terminal completion, cancellation and shutdown release those resources. Neither a client reconnect nor reading a Task starts another execution. After daemon restart, resident or input-waiting work becomes an explicit interrupted error, without replay. Persisting a question is not a promise of restart-resumable execution.

The shared interaction contract is transport-neutral and can be consumed by the web host. A new web interaction endpoint/UI and native clarification-to-form conversion are not part of this adapter delivery; the existing web chat path does not automatically opt in.

## Subscriptions

Modern HTTP uses POST `subscriptions/listen` with `Accept: text/event-stream`; modern GET remains unsupported. Stdio subscriptions share the ordinary channel. The first message is `notifications/subscriptions/acknowledged` with the accepted filter subset. Every subsequent message carries the original request ID in `io.modelcontextprotocol/subscriptionId`.

Supported reader-backed filters are `toolsListChanged`, `resourcesListChanged`, explicit `resourceSubscriptions`, and owned `taskIds`. Unsupported surfaces such as prompts are omitted from the acknowledgment. Task notifications require the Tasks extension capability. They carry the complete current detailed Task, including pending questions or final results, after persistence; they do not carry progress/message events.

The bounded projection stores only hashes of authorized canonical reads, not another event log. It coalesces changes to current committed state at roughly 250 ms intervals. This choice avoids lock inversion between dispatcher admission and Task persistence, and avoids exposing internal event cursors as a replay guarantee. It may omit intermediate states. Reconnect by reading current state and opening a fresh subscription. Existing legacy SSE remains separate and unchanged.

Each subscription accepts at most 32 Task IDs and 32 resource URIs; each observation is bounded to 1 MiB. HTTP permits four concurrent modern streams, preserving room for ordinary requests in the default worker pool. Stdio permits eight listeners. Slow stdio consumers have bounded queues (64 messages/1 MiB), and overflow closes the observer. HTTP socket backpressure closes the stream rather than growing a queue. HTTP authority is rechecked on every observation; task forwarding rechecks the daemon's current authority. Unavailable/revoked sources close the stream without publishing their data.

Outgoing clients expose host-only `listen` with a receiver and cancellation predicate. HTTP uses a separate streaming connection on the existing transport. Stdio uses a single bounded reader/demultiplexer, so ordinary requests continue while listeners are open. Clients validate acknowledgment order, subscription identity and accepted filters. Cancellation closes HTTP or sends stdio `notifications/cancelled`. No subscription survives transport reconnection; no automatic reconnect or tool replay is performed. Network read deadlines still bound transport cancellation latency.

## Apps

HTTP and stdio use the same policy-filtered tool renderer. Modern UI metadata requires a negotiated supported MIME type and discovery advertises UI only with a resource surface. Text fallback and existing app-only tool visibility/write gates remain. The embedded App UI protocol keeps its own `2026-01-26` version; it is not replaced by the MCP protocol version.

## Verification boundaries

Model-free contracts cover typed result discrimination, request binding, input validation, persistence-before-resume, duplicate replies, cancellation, plan preservation, subscriber ordering, filtering, bounded decoding and revocation. Real local HTTP/stdio fixtures exercise Task input and MRTR, subscriptions, and ordinary calls while listening. The runtime loop fixture checks one counted side effect and no replacement planner call; the session-driver smoke checks capacity release and admission of another assignment. These tests are integration/correctness evidence, not model-quality or live workflow proof. No production service restart or installation is required.

Standards: [MRTR](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns/mrtr), [elicitation](https://modelcontextprotocol.io/specification/2026-07-28/client/elicitation), [Tasks](https://tasks.extensions.modelcontextprotocol.io/specification/2026-07-28/tasks), [subscriptions](https://modelcontextprotocol.io/specification/2026-07-28/basic/patterns/subscriptions).

## Argument validation diagnostics

Schema failures retain their safe contract diagnostic in both stdio and HTTP tool results. The diagnostic names the field, expected type or numeric/item bound, and bounded enum choices where applicable. Missing required fields and unexpected fields retain their qualified paths. Invalid argument values are not echoed. Executor diagnostics remain subject to the separate safe-summary policy; this does not expose raw executor errors.

For example, `project.sources.list` with `limit: 10` reports `contract field 'limit' exceeds its maximum (maximum 8)`. An invalid argument is rejected before the tool handler runs. `test-agent-mcp-modern` exercises range, type, enum, nested required fields, item limits and unexpected fields through legacy/modern stdio and modern HTTP, including a private-value non-disclosure check.


Native questions share the same operation owner as MCP Tasks. The first-party
web panel now reads/responds through scoped native controls and reattaches by
persisted Task identity; see [shared user interactions](user-interactions.md).
This does not expose a new MCP workflow-start tool or approval capability.

Concrete operation approval is opt-in and first-party-only. Configured `ask`
operations cannot be approved with `tasks/update`, ordinary elicitation answers,
App tool calls or a model-selected authority field. The native review endpoint
binds the current authenticated caller, session and prepared-operation fingerprint
before selecting host review authority. MCP assignments without that trusted
surface report review unavailable; no modern approval capability is advertised.
