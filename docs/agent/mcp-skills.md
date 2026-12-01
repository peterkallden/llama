# MCP protocol generations and method Skills

The inbound MCP server supports legacy initialized sessions and per-request `2026-07-28` requests on the same endpoint. The outgoing MCP client retains its existing protocol behavior and default `2025-06-18` version.

Modern requests declare `io.modelcontextprotocol/protocolVersion` and an object-valued `io.modelcontextprotocol/clientCapabilities` in `params._meta`. They need no initialize call or session. `server/discover` reports supported versions and implemented capabilities; results carry `resultType: "complete"`. Cacheable reads use `cacheScope: "private"` and `ttlMs: 0`.

HTTP authenticates each request with the existing caller policy and validates `MCP-Protocol-Version`, `Mcp-Method`, and applicable `Mcp-Name` headers against the body. Names support the standard Base64 sentinel encoding. Header mismatch returns HTTP 400 / -32020, unsupported versions HTTP 400 / -32022, and unknown modern methods HTTP 404 / -32601. Metadata does not grant namespace or project access.

Legacy tools, resources, initialization, sessions, Apps and existing Tasks remain on their existing paths. Modern Tasks, subscriptions, server-initiated interactions, file uploads, and workflow execution endpoints are not advertised. Reading method material does not execute it.

References: [versioning](https://modelcontextprotocol.io/specification/2026-07-28/basic/versioning), [HTTP binding](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http), [Skills](https://modelcontextprotocol.io/extensions/skills/overview).
