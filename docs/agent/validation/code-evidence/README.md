# Development evidence read views — 2026-12-02

## Scope and result

Implemented the approved follow-up to `code-evidence-improvement-plan.md`: bounded read-only projection of a bound execution plan, clangd function extents and categorized contract candidates, and optional source excerpts/test discovery in change-impact reports. No new plan store, workflow engine, parser, model inference or knowledge promotion was added.

CPU/Cozo build used `build-agent-cpu-luna`, eight build jobs and `CCACHE_DIR=$HOME/ccache`. Final focused CTest run: **10 passed, zero failed, zero skipped**; see `ctest.txt`. Code, tooling, plan and MCP targets compiled successfully. The verification is interface/collection evidence, not proof of behavioral invariants or project-wide semantic-index coverage.

## Checks

- `test-plan-context`: canonical state remains unchanged; readable status counts, dependencies, blockers and evidence IDs; bounded output, paging, invalid offsets and clipped text.
- `test-tool-adapters`: unchanged default plan read, version-required paging and stale-version rejection; JSON excerpt opt-out, skipped dedicated test search, shared DSL excerpt opt-in and deduplicated test provenance; deep function assertions, separate validation/language/documentation candidates, optional tests, unavailable/malformed/capped extents.
- `test-agent-clangd-protocol`: hierarchical document symbols preserve one-based UTF-16, end-exclusive function extents; flat symbol locations do not claim a function extent.
- `test-agent-code-projection`, `test-tool-catalog`: projection/schema regressions.
- `test-agent-clangd-reference-smoke`: real clangd cross-file references, overload isolation and index lifecycle.
- `test-agent-mcp-app-bridge`, `test-agent-mcp-modern`: existing transport/protocol regressions.
- `llama-agent-context-resolve-transport-smoke`: isolated scoped context composition, unavailable unbound plan, delegated repository boundary and small-budget handling.
- `llama-agent-code-evidence-transport-smoke`: isolated Cozo stores, real clangd and actual stdio MCP. A function longer than the old excerpt yields its assertion at line 24; the next function is excluded. Documentation, validation and optional test collection remain separate. Compact output omits excerpts by default, includes them when requested, and retains readable raw evidence; legacy JSON keeps excerpts.

The first new MCP smoke assumed a single resource page and failed parsing the first 8192 bytes of a larger evidence resource. The server correctly returned `has_more` and `next_offset`. The smoke now follows all pages with an advancing-cursor check; the final run passes. No resource implementation change was needed.

## Limits and ownership

`plan.get` still requires a host-bound plan ID and store. A standalone Codex MCP server does not automatically gain access to Codex's private plan. The new view is optional and does not change execution or choose a project plan.

Contract expressions and adjacent documentation/test excerpts remain lexical candidates. Clangd scope does not resolve macro expansion, inactive branches or behavioral invariants. Missing/ambiguous extents use an explicitly incomplete bounded fallback; source reads cap the function at 200 lines. Category limits are reported. Coverage and source endpoint checks are not an atomic repository snapshot.

The connected tool in the active Codex session reported changes pending during source edits. Current-code proof therefore comes from the isolated fixture and native adapter tests, rather than a claim that the active session's entire repository index was refreshed. New schemas require client rediscovery/restart after installing an updated server.
