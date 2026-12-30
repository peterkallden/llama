# Agent methodology and execution from Codex

Codex can retain its standalone native-tool MCP connection and additionally
connect to the daemon's authenticated MCP HTTP endpoint. The daemon owns method
imports, assignment execution, plans, resource provenance and durable Tasks.
The standalone tool server does not open the daemon's databases.

## Method discovery and explicit execution

The existing host importer installs the versioned bootstrap package and verifies
its definitions before publishing import receipts. One method Skill is projected
per authorized blueprint. Modern clients use `skills/list` and `skills/get`;
legacy clients discover and read the same `SKILL.md` resources through ordinary
`resources/list` and `resources/read`. Reading a method grants no execution rights.

The Skill execution section publishes a `blueprint_ref`, for example
`bootstrap.default:log-analysis-v1`. Supply that exact logical reference to
`delegate_task`, alongside the task and optional `thinking_mode`. It resolves
only to a blueprint in the caller's active verified libraries. Unknown, stale
or out-of-scope definitions are rejected; normal route compilation still checks
available capabilities. Omitting the field preserves ordinary method selection.

The selection is request-local. It does not update global configuration.
Explicit method calls start a fresh turn-scoped plan in the existing caller
session lane; continuation of the same turn preserves its plan. This prevents
an unrelated previous assignment from replacing the requested method without
creating an unbounded set of resident sessions.

Both synchronous and Task results include the actual `method` route provenance
when available and a `plan-context.v1` projection under `plan`. The projection
reuses `plan.get` formatting and is limited to 6,000 bytes. Counts and paging/
truncation fields distinguish a partial overview from the complete stored plan.
Only the plan belonging to that assignment's namespace, project, session and turn
can be included. `plan_unavailable` reports a scope or projection failure.
This is a bounded result view, not an arbitrary plan editor or a connection from
the standalone server's `plan.get` to a different process's active plan.

## Local installation

`scripts/agent-package-codex-runtime.py` stages the daemon and the exact shared
library closure from one build, a private host configuration, a private credential
environment file, the bootstrap package, the runtime launcher and a user service
unit. The existing model definitions and provider contracts are reused. The
package checks that dependencies resolve inside the release or system libraries,
rather than the build tree. Supply `--tool-config` to include existing API provider
contracts and `--namespace`/`--project` to select the authenticated caller scope.

`scripts/agent-install-codex-runtime.py` verifies the staged hashes, backs up local
configuration, installs the dedicated service and appends the native Codex HTTP
connection without replacing the existing tool server.

The installed layout uses:

- `~/agent/releases/<release>/` for immutable runtime files and a build manifest.
- `~/agent/bin/llama-agent-codex-daemon` for the selected executable link.
- `~/agent/codex-runtime-current` for its accompanying method/provider assets.
- `~/agent/config/agent-host-config-codex-runtime.json` and `codex-runtime.env`.
- `~/agent-data/codex-runtime/` for the daemon-owned stores and cache.
- `llama-agent-codex-runtime.service` in the user's service manager.

The launcher loads the existing model credential file by reference. Credentials
are not passed on command lines or committed to the repository. The native Codex
HTTP connection requires its own bearer credential; deployment keeps that local
configuration private. The HTTP listener uses a separate loopback port from JSONL
and the web adapter. It must be ready before restarting Codex.

## Validation

`test-agent-mcp-method-selection` covers authorized/unknown/out-of-scope method
selection and plan projection ownership. Existing MCP Skills, Tasks, interaction,
subscription and workflow tests retain responsibility for their shared contracts.
`scripts/agent-codex-runtime-smoke.py` checks the actual HTTP server, both discovery
surfaces, invalid-method rejection, and optionally real delegated execution through
synchronous calls or durable Tasks. It records protocol messages without
Authorization headers. Real Codex client execution is a separate acceptance check;
protocol support alone does not establish that the client uses every extension.

## Tool coverage and authority

The runtime uses the existing dynamic `all-configured` profile, including configured
OpenAPI providers, repository and code navigation, datasets and log records,
documents, graphs, memory proposals, diagnostics and development tools. Existing
sandbox and diagnostic settings are copied from the supplied tool configuration.
Write authority is enabled for this authenticated local caller; it does not
approve individual operations. Existing `ask` and `deny` operation reviews are
retained. A command requiring review must still use the host's trusted interaction
path; model text cannot approve it.

Availability still depends on native bindings and installed dependencies. Tools
requiring an active plan, an interactive host or a particular chat-owned artifact
are not fabricated as standalone tools. Delegated assignments use the existing
workflow runtime and return their own bounded plan view. Neither this profile nor
reading a method grants access outside the registered repository/project scope.

Development discovery returns up to 16 observed manifests per page. Supply
`offset=page.next_offset` to continue; `limit` can reduce the page size. The
`page.observed_total` counts only manifests found by the bounded source scan;
`page.scan_complete` distinguishes traversal coverage from pagination. Results
reflect the current filesystem on every call, so edits between pages may change
ordering. Common configuration suggestions and requirements are under `guidance`.
A configured clangd provider whose source database exists but whose private
cache is not yet initialized reports `compilation_database_status=preparing`.
Missing sources and synchronization failures remain unavailable.
