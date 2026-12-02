# Context resolve correction, 2026-12-02

The custom Codex audit capability list omitted `context.resolve`. The repository example and audit preflight now require it; deployed copied configurations need the same additive entry and a client reconnect. No new storage or write capability is introduced.

An isolated MCP/Cozo smoke also reproduced a 525-byte serialized context result for a 512-character request after all optional sections had been removed. Mandatory project-source metadata remained. The native tool view now returns `tool.context.output_budget` with class `limit` when that final metadata cannot fit, preserving provenance and coverage rather than silently exceeding the requested budget.

Verification used the CPU/Cozo build, eight jobs and the existing ccache. Four tests passed without skips: `test-agent-project-sources`, `test-agent-mcp-app-bridge`, `test-agent-mcp-modern`, and `llama-agent-context-resolve-transport-smoke`. See `ctest.txt` and `smoke-result.json`.

The native regression covers oversized bound-source metadata. The transport smoke checks repository/memory composition, hidden-source rejection, an unbound plan as an unavailable section, repository path boundaries, and bounded output or a typed limit error. It uses temporary Cozo stores and no model. Production stores and running services are not used by the tests.

Impact-option, richer-contract and plan-view changes remain proposals in `docs/agent/code-evidence-improvement-plan.md`; they are not implemented by this correction.
