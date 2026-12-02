# Memory relevance and graph projection - 2026-12-02

## Scope and implementation

The approved correction addresses unsupported memory hits, missing Cozo relation scoring, and explicit graph queries constrained by the startup orientation's small projection. No new store, workflow engine, learned ranker or promotion path was introduced.

Nonempty text/embedding queries require positive direct or visible relation support before recency, importance and record confidence contribute to ranking. Empty internal queries retain browse behavior; scoped list/inspect APIs are unchanged. Match metadata explains the method, terms, scores and up to eight strongest supporting relation records. It explicitly does not establish truth.

Candidate scoring is shared by in-memory, Cozo and SQLite stores. Both endpoints must be visible. Current temporal filtering happens before relation propagation and limiting, preventing hidden, expired or superseded seeds and avoiding underfilled results caused by obsolete top candidates. Original relation timestamps are preserved; history mode retains historical relationship context. The existing one-hop expansion and ranking weights remain in use. Memory relations remain separate from the project context graph.

`context.resolve` uses the requested serialized budget and `graph_limit` (1-16, default 8) through the same graph projection. Explicit results identify lexical matching and selection limits. The legacy startup entry point keeps its three-seed/1800-character footprint. Source-currentness checks, proposal status, model-selected delegated reads and final output-budget enforcement remain unchanged.

## Verification

CPU/Cozo build used eight jobs and the existing ccache. Final focused CTests: **18 passed, zero failed, zero skipped**; see `ctest.txt`. A separate targeted SQLite build/test passed the same retrieval fixture; see `sqlite-ctest.txt`. The main build keeps `LLAMA_AGENT_STORAGE_SQLITE=OFF`; no full SQLite-enabled runtime build is claimed.

The shared fixture runs against all three backends and covers:

- Direct text and embedding hits, and a relation-only neighbor.
- Graph expansion disabled, and positive match explanations.
- A high-importance/high-confidence unrelated rule and a query with no support.
- A hidden project's seed linked to a visible record.
- Expired, future and superseded seeds; explicit historical relationships and an as-of date before relation creation.
- Empty-query browse behavior.
- A valid partial match behind twenty expired exact matches, with limit one.
- Cross-kind seeds and a strongest supporting relation arriving after more than eight weaker paths; the explanation retains the score-producing path.

The native tool suite also checks additive memory match metadata and an empty unsupported search. Six graph nodes fit an explicit 6000-character request above the old 1800-character ceiling; the startup projection stays within its old cap. Explicit graph-limit reduction and invalid limits are tested in a separate project scope.

The model-free MCP/Cozo smoke seeds only a new temporary store through a test fixture builder. Actual `memory.search` returns the direct seed plus its relation-only neighbor, excluding an unrelated fresh rule with confidence 1. An unsupported query returns an empty result. Match metadata and false truth-establishment flags survive transport. Explicit graph-limit schema/budget handling, unavailable unbound plan, source authorization and small-budget errors remain covered. See `memory-results.json` and `mcp-smoke.json`.

The existing memory-context and memory-query fallback tests are now registered in CTest, and the memory-learning test runs with assertions active. Learning/admission, plan, code tools and MCP compatibility tests pass in the same selection.

## Limits and delivery boundaries

These checks validate retrieval and integration, not improved model answer quality. Text matching remains lexical; vector matching requires an existing embedding provider. Importance/confidence are ranking annotations rather than verification. No automatic knowledge capture, deletion, rewriting or promotion occurs. Reads do not establish an atomic snapshot, and final ranking still uses the configured bounded candidate pool. Larger-scale retrieval performance and free-form agent-task usefulness were not measured.

The SQLite check compiles the same fixture and SQLite storage source against the built shared memory library in a separate temporary CMake project. It does not change the main CPU/Cozo configuration. All fixture stores and graph proposals are isolated from user data. No production daemon restart or push is part of this sweep.
