# MCP protocol generations and method Skills

The inbound MCP server supports legacy initialized sessions and per-request `2026-07-28` requests on the same endpoint. The outgoing MCP client retains its existing protocol behavior and default `2025-06-18` version.

Modern requests declare `io.modelcontextprotocol/protocolVersion` and an object-valued `io.modelcontextprotocol/clientCapabilities` in `params._meta`. They need no initialize call or session. `server/discover` reports supported versions and implemented capabilities; ordinary results carry `resultType: "complete"`, while negotiated Task creation returns `resultType: "task"`. Cacheable reads use `cacheScope: "private"` and `ttlMs: 0`.

HTTP authenticates each request with the existing caller policy and validates `MCP-Protocol-Version`, `Mcp-Method`, and applicable `Mcp-Name` headers against the body. Names support the standard Base64 sentinel encoding. Header mismatch returns HTTP 400 / -32020, unsupported versions HTTP 400 / -32022, and unknown modern methods HTTP 404 / -32601. Metadata does not grant namespace or project access. Legacy sessions retain the initialized client capabilities and negotiated version; requests continue to use current authenticated caller policy. A namespace or project change requires a new initialization.

Legacy tools, resources, initialization, sessions, Apps and existing Tasks remain on their existing paths. Modern Tasks are described in [MCP Tasks](mcp-tasks.md) and advertised only with a ready durable backend. Modern form interactions, outgoing peers, subscriptions and Apps negotiation are described in [MCP interactions and subscriptions](mcp-interactions.md). File uploads and new workflow execution endpoints are not advertised. Reading method material does not execute it.

References: [versioning](https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning), [HTTP binding](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http), [Skills](https://modelcontextprotocol.io/extensions/skills/overview).

## Skills derived from methodology

One Skill is projected per blueprint from an active, verified library that the authenticated caller can access. Standalone procedures are supporting files. This is a deterministic view of existing package definitions, import receipts and `template_library_snapshot`; there is no Skill store or workflow engine.

`agent-mcp-skills.{h,cpp}` renders and hashes exports. `agent-mcp-library-skills.{h,cpp}` connects that projection to the existing read-only library verifier. The daemon additionally pins reads to its verified startup snapshot. Stdio verifies existing receipts and persisted definitions at startup; it does not install missing libraries. Both transports then read immutable definition snapshots rather than concurrently inspecting mutable plan/memory stores. Every read rechecks current configured library access, source fingerprint and receipt bytes against that snapshot. Stdio re-reads its host library configuration, while the daemon uses its active configuration snapshot. Changing library configuration still follows the daemon's existing restart rules.

The shared library verifier uses `common_agent_bootstrap_package_defaults` to compare canonical installed definitions without importing into temporary stores. The Skills read path does not call importers, embedders, inference providers, plan executors, or store write operations. Invalid libraries are diagnosed and omitted independently.

Modern clients advertise `io.modelcontextprotocol/skills` in their per-request client capabilities, then call `skills/list` or `skills/get` with a Skill URI. Discovery advertises Resources and Skills with `directoryRead: false`. Missing client capability returns -32021. Legacy clients list and read the exact same generated files through `resources/list` and `resources/read`.

Each export contains `SKILL.md`, referenced procedures, the package workflow closure and artifact profiles where applicable, plus the canonical package definition. The root document includes purpose, goal, success criteria, constraints, assumptions, steps and capability prerequisites. Execution capability is independent of permission to read the method. Empty or overlong descriptions are unavailable rather than truncated.

Files use relative links. File SHA-256 digests and byte sizes are computed over final UTF-8 bytes. The export revision includes the renderer version, library identity, source fingerprint and complete rendered file closure. A procedure, workflow or rendering change therefore produces a new URI. The generated directory immediately above `SKILL.md` matches its valid, deterministic frontmatter name.

Only exact files in a freshly authorized manifest can be read. There is no filesystem path resolver behind `skill://`. Old URIs either retain their original bytes or become unavailable; they never resolve to a new export. Each export is bounded to 512 files and 16 MiB, with explicit diagnostics on overflow and no instruction truncation. Existing transport response-size budgets still apply and can reject a large read explicitly.

Listings are ordered by URI. Each page contains up to 32 complete Skill entries and targets a 256 KiB manifest budget. Cursors bind to caller identity, namespace, project, profile, visible library revisions and exported manifests. A scope or library change requires a new listing. Cursors are navigation state, not authorization tokens.

## Verification

Build `test-agent-mcp-dual-era`, `test-agent-mcp-skills`, existing template-library tests, both transport smokes, `llama-agent-mcp-stdio-server`, and `llama-agent-daemon` with ccache. Run the registered MCP/template-library CTests. With Cozo enabled, `llama-agent-mcp-skills-transport-smoke` seeds an isolated fixture and tests persisted receipts across process restarts, allowed/denied projects, modern and legacy reads, live library revocation, complete manifest digests, and HTTP header validation. No model is required.

Manual isolated transport check:

```sh
python3 scripts/agent-mcp-skills-smoke.py build-agent-cpu-luna --output /tmp/mcp-skills-smoke
```
