# Project sources and analysis targets

Project identity remains the existing namespace/project scope. A project can own
several approved Git working trees or directory roots. Source registration is
host authority; graph descriptions, research observations and model proposals
never grant filesystem access.

## Registration and explicit approval

`project.sources.list` returns the current registry revision, approved sources,
profiles, default selection and pending proposals. Model-facing inventories use
bounded pages (`offset`, `limit`, maximum/default 8); follow `next_offset` with
`expected_revision`. A revision change requires restarting the listing. Host
settings retain full reviewed descriptions. `project.sources.propose`
accepts a source description and returns a pending proposal. It checks bounded
metadata and normalizes locations for review; it does not expose file contents,
activate the source or start a provider.

A description contains `name`, `root`, `kind` (`git` or `directory`), `writable`
(default false), optional `profiles` (`id`, `compile_commands`) and optional
`development_profiles` referencing existing host profiles. It cannot select an
executable or invent a build/test command. Git roots must be working-tree roots;
linked worktrees with a `.git` file are supported.

The authenticated web client's **Project sources** panel displays the exact
proposal. Approval requires the review checkbox and an explicit request bound
to `proposal_id` and `expected_revision`. Changed registry revisions and changed
canonical locations require review again. Rejection does not activate access.

The shared first-party host API is:

```text
GET  /api/v1/projects/{project_id}/sources
POST /api/v1/projects/{project_id}/sources
```

POST operations are `propose`, `approve`, `reject`, `remove`, and `set_default`.
Administration operations require `confirmed: true` and `expected_revision`;
approval/rejection selects `proposal_id`, removal/default selection uses
`source_id`. Authentication and project visibility use the existing web path.
Writes require first-party JSON requests and reject unrelated browser origins.
The transport's authenticated write authority is also required for changes.

The host endpoint uses the daemon's reserved `_host.project.sources` operation;
this is not a model/MCP tool and cannot be activated by setting a tool argument
or the model's generic write flag. Operator JSONL clients may use that reserved
operation with authenticated write authority and the exact proposal/revision.
MCP models can list and propose but cannot approve or remove sources.

Registry records use the existing resource store's blob/catalog backend, in a
reserved host namespace partitioned by the original namespace/project. Ordinary
resource inventories and external daemon namespace selection cannot access that
partition. No new database or alternate project catalog is introduced. Updates
are serialized within the host, use registry revisions for review conflicts,
and detect conflicting same-revision publications when reading shared storage.
Concurrent writers in separate host processes are not a distributed transaction
service; a publication conflict fails closed for operator review.

## Selection and propagation

The relevant code, repository, workspace and development tools accept optional
`source_id` and `analysis_profile`. Graph tools and `context.resolve` also accept
an explicit selection. IDs reference approved project records, not caller-owned
paths. A single source is selected automatically; otherwise the explicit project
default is used. With no default, the caller must select a source from the list.
Unknown, unavailable or revoked IDs never fall back to the startup repository.
Multiple analysis profiles require an explicit profile for code operations;
`code.inspect` can describe the source without choosing a semantic provider.

The host resolves a source once for a composite call and pins its bindings through
child calls. `code.change_impact` therefore reads symbols, source and related tests
from the same target. Results identify `project_source`, including source ID,
registry revision, permissions and selected analysis profile ID. Roots and profile
configuration remain available through the approved source inventory.

Read-only sources reject file patches. Legacy development targets must be among the
source's approved host profile references. Host lifecycle adapters are shared
capabilities and accept per-run project choices bound to a source snapshot. Sandbox workspaces include the source
ID in addition to project identity, while resource authorization retains the
original project scope. No atomic change or automatic build across repos is
provided. Source snapshots record their source identity; patch/build/test reject
snapshots from another source or old snapshots without source identity.

Graph file/symbol proposals with an explicit source selection record a separate
`project_source_id` in their identity. Provider symbol keys and source references
remain unchanged. Two repos with
the same relative path remain distinct. Existing graph nodes are not relabeled
or guessed into a source. Git freshness checks resolve against approved sources;
unregistered, modified or unverifiable evidence remains unknown.
Previously read file evidence is rechecked against its recorded source and hash,
not against whichever repository happens to be the startup default.

## Providers and indexing

Approved C-family profiles start bounded background indexing immediately. A
single warmup worker bounds concurrent startup; providers are isolated by project,
source, canonical root and profile configuration. `auto` or `clangd` semantic
backends use clangd when compiled in; disabled/unavailable providers leave
explicitly labeled text analysis available. A plain directory needs no semantic
profile. This version does not add Python, TypeScript or document embeddings.

Source listings expose queued/indexing/provider status. Provider readiness is not
proof of complete index coverage. Approved databases are synchronized into a source/profile-specific persistent
`compile_commands.json` cache using the existing managed-copy mechanism; the
approved source file is not rewritten. Nonstandard database filenames therefore
do not accidentally select another database in the same directory. Existing
filesystem watchers and database synchronization remain responsible for invalidating clangd after changes.
Source removal denies new operations and removes queued indexing/provider cache
entries. Already admitted bounded calls can finish; their results retain the old
source identity and revision. Reusing a revoked source requires a new proposal
and approval. Provider capacity is bounded at 128 instances per host process.

## Workflows and compatibility

Deliberate, research and development workflows use the existing tool discovery
and can choose a source or propose missing registration. The host resolves access
and providers. Graph and memory retain evidence and decisions, not permissions.
Read-only developer/code-analysis profiles expose listing only; registration
proposals are available in the analysis/project proposal profiles. Custom tool profiles must include `project.sources.list` and, when desired,
`project.sources.propose`; models should list sources before choosing among several.

Legacy `tools.repository_root` migrates only into its configured scope:

```json
{
  "tools": {
    "repository_root": "/work/backend",
    "repository_namespace": "local",
    "repository_project": "llama-agent"
  }
}
```

The shown namespace/project values are defaults. Existing host configuration is
trusted migration authority: the initial source retains the old read/write and
host development-profile capabilities. Migration only occurs for an untouched
registry, never after removal or a user proposal. Configure the actual existing
scope explicitly when it differs. New web projects do not inherit this root.
CLI/stdio startup with an explicit memory project binds the legacy root to that
startup namespace/project. Project-less CLI use retains the legacy single-root path.

## Verification

`test-agent-project-sources` covers proposal/approval separation, review revision
conflicts, source selection, namespace/project isolation, identical relative
paths, path escape, read-only patch rejection, cross-source snapshots, development
profile rejection, hidden registry records and revocation through an existing
adapter view. Existing tool, graph, scope and clangd tests remain regressions.

Build and run the isolated real-service functional smoke:

```bash
cmake --build build-agent-cpu-luna --target llama-agent-daemon llama-agent-web test-agent-project-sources -j8
ctest --test-dir build-agent-cpu-luna -R '^test-agent-project-sources$' --output-on-failure
python3 scripts/agent-project-sources-smoke.py build-agent-cpu-luna --output /tmp/project-sources-smoke
```

The smoke uses temporary stores, dummy credentials, loopback ports and a nonexistent
model path; it exercises host/tool behavior without model inference. It does not
prove model selection quality or cross-repository semantic-index completeness.

See the [executed integration verification](validation/project-sources/README.md) for results and evidence limits.

### Host shutdown

CLI, daemon and stdio hosts own a source-index lifetime guard. Shutdown joins the
background worker and releases clangd providers before static watcher/parser
dependencies are destroyed. In-flight warmup finishes before process exit; queued
warmups are discarded. The stdio smoke closes input immediately after listing an
approved source with an analysis profile to exercise this path.

## Persistent source index cache

The host uses the existing `fs_get_cache_directory()` location: `LLAMA_CACHE` when set, otherwise the platform's llama.cpp user cache. Under it, `agent-source-index-v1/<identity>/compile_commands.json` is deterministic for the existing provider identity (namespace, project, source ID/root, analysis profile/database, clangd executable and request timeout configuration). Clangd stores its own `.cache/clangd/index` shards beside that managed database, so a process restart can reuse them. Compilation database edits still go through existing validation, atomic publication and session refresh; reuse does not establish index completeness.

The dedicated root and each identity directory must be real directories, not symlinks. On POSIX, the host checks ownership and applies owner-only permissions; other platforms use their existing per-user cache access controls and filesystem permission support. A symlink or non-regular cached database is rejected. No raw source paths are used as directory names, and no new cache database or authorization route is introduced. Source removal still denies future tool access and releases queued/in-memory providers; persisted shards are not automatically deleted and cannot authorize a removed source.

`test-agent-project-sources` verifies reuse from a second process, scope/source/profile/database separation, private permissions and link rejection. The real-clangd reference smoke separately checks emitted index shards and correct cross-file symbol identity after session restart.

## Language analysis profiles

Existing profiles containing `id` and `compile_commands` remain clangd profiles. Additional profiles use a registered server and an existing source-local project file:

```json
{
  "profiles": [
    {"id": "cpp", "compile_commands": "build/compile_commands.json"},
    {"id": "rust", "server": "rust-analyzer", "project_file": "Cargo.toml"},
    {"id": "dotnet", "server": "csharp-ls", "project_file": "Application.sln"}
  ]
}
```

The existing source proposal/approval process also approves these profiles. Project files are canonicalized and must remain inside the authorized source root. Rust requires `Cargo.toml`; C# accepts `.sln`, `.slnx` or `.csproj`. Server executable settings belong to host configuration, not the source proposal. Profiles do not grant access to other repositories or external language-server documents. No separate language registry or knowledge store is created.

Project-scoped lifecycle specifications can be proposed through `development.profile.propose` and reviewed through the same source-proposal approval path. They preserve the source identity when approved and persist in the existing source registry. See [development lifecycle](development-lifecycle.md#project-owned-specifications) for adapter opt-in, manifest freshness, snapshot binding and revocation semantics.

Source inventories declare coverage separately for source pagination, compatible configured lifecycle adapters and unprobed runtime readiness. Adapter inventories and each source's development_profiles/development_specs are part of the model-facing result contract, including compact DSL. A complete empty adapter list means no compatible configured adapter is available to this caller; it is not a probe of the machine's installed environments.
