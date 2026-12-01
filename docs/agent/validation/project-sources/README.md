# Project source integration verification

Verified on 2026-11-30 with the CPU/Cozo host build. No production daemon was
restarted, no existing project settings were changed and no model inference ran.

## Results

- Built daemon, web adapter, CLI and stdio-MCP server with ccache and eight build jobs.
- [Six CTests passed](ctest.txt): tool adapters, catalog, clangd protocol, project
  sources, daemon scope and native MCP App/delegation bridge.
- The web example typecheck/Vite build passed. All 119 frontend tests passed
  across 17 files, including the source review API contract.
- [The isolated functional smoke passed 13 checks](smoke-result.json), including
  real clangd, source-scoped managed compilation databases, explicit proposal
  approval, cross-project denial, revocation, HTTP/stdio MCP, and persistence
  of source authority and graph identities across a Cozo-backed daemon restart.

The smoke uses generated temporary directories, dummy credentials and a nonexistent
model path. It starts its own daemon/web processes on loopback ports and shuts them
down after verification. It does not change the active host or measure model source
selection quality. CLI execution was compiled; the shared host assembly, migration
and tool behavior were exercised by contracts and the MCP hosts.

## Reproduction

See the [source contract and operating guide](../../project-sources.md).
Enable `LLAMA_BUILD_TESTS=ON` in the local build configuration before building the
CTest targets. Read-only developer/code-analysis profiles expose source listing;
registration proposals remain in proposal-enabled profiles. Tests retain this
existing read-only invariant rather than weakening it.

Detailed local build/web/smoke logs were retained under `/tmp/project-sources-*`.
The committed artifacts preserve the final passing results; temporary log paths
are not durable archives. The scientific Recirculation artifacts were not changed.

## Installed-host shutdown follow-up (2026-12-01)

The first real Codex-profile exit check exposed a static-destruction race: the
source-index worker was still subscribing its watcher after the watcher's excluded
directory set had been destroyed. A main-scope lifetime guard now joins the worker
and releases providers before static destruction in CLI, daemon and stdio hosts.

The same initialize/list/source-inventory/EOF sequence completed with exit code 0
in three consecutive runs using the existing Codex configuration. The isolated
smoke passed 14 checks, now including EOF after background index startup. Six
source/tool/daemon CTests passed; the additional file-watch executable was initially
absent, then built and passed separately. No model inference was used.
