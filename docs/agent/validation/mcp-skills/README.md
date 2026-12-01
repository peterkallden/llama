# Read-only MCP Skills verification

Verified on 2026-12-01 with the existing CPU/Cozo build and `CCACHE_DIR=$HOME/ccache`, using eight parallel build jobs. No model was loaded. No production service was restarted or installed, and no push was performed.

## Build and tests

Built both `llama-agent-daemon` and `llama-agent-mcp-stdio-server`, the two MCP transport smoke targets, and all six C++ test targets below. The final registered suite passed **9/9**, with no skips; see [CTest output](ctest.txt).

- `test-agent-config-bootstrap`
- `test-agent-bootstrap`
- `test-agent-template-library-store`
- `test-agent-template-library`
- `test-agent-mcp-dual-era`
- `test-agent-mcp-skills`
- `llama-agent-mcp-skills-transport-smoke`
- `llama-agent-mcp-stdio-server-ctest`
- `llama-agent-mcp-http-inbound-dispatcher-ctest`

The first protocol-only sweep was independently verified before its local commit; see [protocol verification](../mcp-dual-era/README.md).

## Evidence covered

The protocol fixture verifies all three legacy versions over real stdio streams and loopback HTTP, including negotiated version and initialized capabilities in the resource callback context. Modern discovery and tools work without initialization or a session. Tests cover private zero-TTL metadata, unsupported-version errors, Base64 names, header mismatch, malformed resource parameters, authentication, modern GET/DELETE rejection, and invalidation of legacy sessions after authenticated scope changes.

Skills contracts verify deterministic manifests and exact bytes/digests, direct get/read consistency, pagination and cursor invalidation after scope or revision changes, procedure/workflow changes, inactive revisions, missing dependencies, exact virtual-file membership, and both export budgets. An invalid or uninstalled library does not block an independent verified library. A read does not repair a missing definition. Snapshot-backed reads work with unopened live definition stores, so concurrent mutable plan/memory access is unnecessary. Missing execution capabilities do not hide authorized method instructions.

The [transport summary](transport-summary.json) records six isolated checks: three stdio process lifetimes with allowed/denied projects, a real HTTP server with modern and legacy clients, and two daemon lifetimes reading the same persisted Cozo receipts with two authenticated project policies. The smoke verifies every listed file's size and SHA-256, modern and legacy access, live stdio library revocation, required Skills client capabilities, and header validation. The daemon fixture uses a nonexistent model path and no embedding model; startup and all reads succeed without inference.

## Boundaries

These are protocol, authorization, rendering and persistence tests. They do not measure model use of Skills or workflow quality. Modern Tasks, directory reads, interactions, uploads, outgoing-client upgrades and production deployment remain outside this delivery. Existing transport response-size budgets continue to apply.
