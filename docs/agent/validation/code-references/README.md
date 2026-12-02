# Cross-file reference investigation, 2026-12-02

## Scope and observations

Source baseline: `6ac447bf43`. This is a read-only investigation of `code.references`; the associated implementation changes improve MCP argument diagnostics, not the clangd session. No live MCP configuration or service was replaced.

The active MCP query for `agent_mcp_normalize_request` initially returned only its definition at `tools/agent/mcp/agent-mcp-server-protocol.cpp:85:6`. Source search independently found calls in the HTTP and stdio transports. A later live query exceeded the configured tool timeout. The compilation database was eventually reported available with 963 unique source files; this is not proof of index completion.

## Does clangd support these calls?

Yes. An isolated real-clangd LSP experiment used the unchanged source and exact compilation database entries for four translation units:

- `tools/agent/mcp/agent-mcp-server-protocol.cpp`
- `tools/agent/mcp/agent-mcp-http-server.cpp`
- `tools/agent/mcp/agent-mcp-stdio-server.cpp`
- `tests/test-agent-mcp-dual-era.cpp`

The process used `-j=2`, UTF-16 offsets and a private compilation database. Stderr was directed to a file, and stdout was continuously consumed. Only the definition file was opened. `textDocument/references` queried zero-based position `(84,5)` with `includeDeclaration: true`. Repeated queries during background indexing produced counts `1,1,1,1,1,7,7,9` and then stopped after both transport callers were present. The final nine locations include the definition, declaration, two HTTP calls, one stdio call and four test uses. See [raw results](clangd-four-tu-results.json). The count progression demonstrates that an early one-location result is not evidence that no callers exist. The four-unit experiment is not a full-project coverage test.

Clangd explicitly indexes function calls as references: <https://clangd.llvm.org/design/indexing>. Its troubleshooting guide recommends inspecting stderr and the compilation commands: <https://clangd.llvm.org/troubleshooting>.

## Confirmed integration defects and limitations

1. **Unread stderr can stall the session.** `agent-clangd-session.cpp` creates a separate stderr pipe but does not consume it. A diagnostic harness linked the current `libllama-agent-code` and requested `textDocument/references` from the existing fake clangd test executable with a 1500 ms request timeout. The direct fake process succeeded. A wrapper that first wrote 262144 bytes to stderr and then exec'd the identical fake process timed out. This proves backpressure susceptibility in our session. It does not prove that the live timeout had this sole cause; its stderr was not retained.
2. **The index directory is process-local.** `private_index_cache()` in `agent-project-source-bindings.cpp` creates a random temporary root per process. Clangd stores background-index shards beside the compilation database, so restarting this integration does not reuse that directory's shards. This causes a new warm-up opportunity; it does not explain every incomplete query by itself.
3. **Progress is consumed only while a request is reading.** `send_request()` processes progress notifications; an idle session has no continuously running stdout reader. Therefore a cached `index_activity` observation is not a current completion signal. A future reader must acknowledge server requests and consume notifications while idle, without racing request reads.

The reference request itself uses the correct method, position conversion and declaration option. The isolated experiment shows that this location can resolve the actual callers. No evidence currently warrants replacing semantic references with text matches or introducing a second parser/indexer.

## Smallest coherent follow-up

- Give the clangd session continuous, bounded stderr draining and a bounded private diagnostic tail. Preserve safe model-facing errors; do not emit source text or unbounded logs.
- Give stdout one reader that dispatches responses by request ID and handles progress/server requests while idle. Keep lifecycle, timeout, cancellation and refresh ownership explicit; join readers before destroying process pipes. Reuse the established subprocess lifecycle patterns rather than adding a second code-analysis service.
- Put index shards in an owner-only persistent cache keyed by the existing authorized project source, analysis profile and compilation database identity. Preserve source/scope isolation; do not turn cache reuse into an authorization bypass.
- Preserve incomplete/unknown coverage. Report observed readiness and diagnostics separately; a successful request or completed progress token is not proof that every translation unit parsed successfully.
- Add a fake-server stderr-flood and idle-progress contract, plus a small real-clangd smoke with a header, definition and two separate callers. The semantic smoke must eventually contain both callers and distinguish unavailable clangd from a passing empty result. Repeat after process restart to check cache reuse.

Implement process I/O first, then rerun the real caller query before changing indexing policy. Do not warm the index by opening every repository file or label text search results as semantic references.

## Verification in this sweep

The CPU/Cozo build used eight jobs and the existing ccache. Four model-free CTests passed: `test-agent-mcp-modern`, `test-agent-mcp-dual-era`, `test-agent-mcp-peer-transport`, and `test-agent-clangd-protocol`. The expanded MCP test covers the new argument diagnostics; existing clangd tests remain unchanged. The real-clangd experiment and stderr-flood diagnostic are separate observations, not claims that the follow-up fixes are implemented.


## Implemented follow-up

The follow-up replaces per-request stdout reading with one continuous reader and a single expected-response slot. It acknowledges progress creation and consumes notifications while idle, drains stderr into a private 8 KiB tail and joins both readers before process-pipe destruction. Public calls remain serialized and existing frame limits remain. Timeout, malformed output and unexpected EOF release the failed session; a subsequent request can start a clean session. Status exposes reader liveness and diagnostic byte counts, never log contents. Progress observations still do not establish complete source coverage.

Source providers now reuse `fs_get_cache_directory()/agent-source-index-v1/<provider-identity>/compile_commands.json`. The existing namespace/project/source/profile/configuration key remains the partition boundary. Dedicated directories are private, POSIX ownership is checked and directory/database symlinks are rejected. No new authorization path, semantic fallback or index database was added. See [code analysis](../../code-analysis.md) and [project sources](../../project-sources.md).

### Final verification

- CPU/Cozo build: passed with eight jobs and the existing ccache.
- Seven CTests: passed, zero failures or skips; see [results](fix-ctest.txt). The initial broader run found one unbuilt projection-test executable; it was built and the complete selection was rerun.
- Ten consecutive process-lifecycle contract runs: passed; see [repeat log](fix-repeat.txt). The contracts include 256 KiB stderr flooding, progress during idle, unrelated response IDs, timeout, malformed output, EOF, refresh and restart.
- Real-clangd smoke: both cross-file callers found, unrelated overload excluded, fresh provider session repeated successfully and `.idx` files present in the persistent cache. Missing clangd is an explicit skip, not a passing empty result.
- Full MCP fixture with temporary Cozo stores: two separate server processes returned four semantic references each (definition, declaration, both callers), reused the same cache and exited zero. See [fixture observations](mcp-fixture-results.json).
- Full MCP query on the actual repository, limited to the four predeclared compilation database entries above: two separate server processes returned nine references each for `agent_mcp_normalize_request`, including HTTP and stdio callers, reused the same cache and exited zero. See [repository observations](mcp-repository-results.json). This is not a full 963-unit index-coverage claim.

All tests used isolated state and cache directories. The active Codex MCP connection and production daemon were not replaced or restarted. Source files were not edited by the smokes. The implementation and evidence were verified locally; no push is part of this delivery.
