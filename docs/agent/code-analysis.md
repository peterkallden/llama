# Source Code Analysis

Llama-agent exposes source navigation through the `code` tool family. The
family is separate from `diagnostics`, which covers compiler output, test
failures, formatting, include traces and native crash reports.

## Current operations

| Tool | Behavior |
| --- | --- |
| `code.inspect` | Reports whether the host has an authorized repository and which semantic operations are available. |
| `code.refresh` | Reconciles watched files and schedules a fresh clangd session for the next semantic query. |
| `code.symbols` | Finds symbol definitions through the semantic provider, or bounded text matches when no provider is configured. |
| `code.references` | Finds references through the semantic provider, or bounded text matches when no provider is configured. |
| `code.calls` | Returns one-hop callers/callees from a semantic provider and a relationship projection using the shared visualization contract. |
| `code.impact` | Traverses a bounded multi-hop call neighborhood from an explicit source location and returns the same generic relationship projection. |

Text matches are not resolved symbols. Static call relationships describe
provider-reported source structure; they do not establish path feasibility,
runtime behavior, execution, or complete change impact. `code.impact` is
bounded to depth 1–3, 2–64 nodes and 1–128 edges. It requires a semantic call
provider and source locations (including symbol names) from that provider to
continue traversal. If a provider omits a name or reports partial coverage, the
result is marked incomplete rather than filled with guessed relationships.

Traversal expands only the opposite endpoint of each incoming/outgoing relation,
resolves the starting selection to the provider's canonical location, and merges
repeated edge observations without losing call-site provenance. A self-call does
not consume two node slots. Reaching a node or edge count exactly does not imply
truncation; excluded relationships or unexpanded depth boundaries do. Provider
calls are bounded by the node budget and the tool's configured timeout, checked
between calls and after each response. An in-flight provider call remains subject
to the provider's own timeout; traversal does not interrupt that call.

Each provider page and the final tool response are limited to 64 KiB. Provider
failures retain their failure class and retryability. Result-level coverage and
limitations come from the final validated graph so that projection exclusions
cannot be presented as complete analysis. Responses declare UTF-16 columns and
the number of provider requests. Accumulated limitations are bounded explicitly.

The host owns the repository root and provider configuration. The current
clangd provider is enabled through the existing
`diagnostics.semantic_backend: clangd` host setting for compatibility with
deployed configurations. It is wired through the shared host tool resolver, so
CLI and daemon tool execution use the same bindings and resolved repository
root, including when that root comes from the host tool context. The provider and its LSP
transport are implemented under `tools/agent/code/`; native compiler and crash
diagnostics remain under `tools/agent/diagnostics/`.

The stdio MCP server retains its clangd provider while refreshing tool policy
for each call. The daemon also keeps one host-owned provider across turns so the
watcher and LSP session do not restart with every per-turn tool view. Indexing is asynchronous and the provider cannot establish
project-wide index coverage: clangd results therefore report `complete: false`
and an explicit coverage limitation even when all returned entries were parsed.
An empty result does not prove that a symbol or caller is absent. The Codex MCP
audit profile includes `code.impact`; its bounded graph has the same limitation.
For a regular source file supplied as `code.symbols.path_hint`, the provider
opens and parses that file before querying the workspace index. Directory hints
and searches without a hint remain subject to asynchronous index availability.
`code.inspect` reports the configured `compile_commands` setting and marks
project index coverage as unknown; the setting `auto` is not a resolved path.
With an explicitly configured compilation database it reports whether that
database can be read, and an optional repository-relative `path` reports
whether the source is present, or null when this cannot be determined. It also
reports the number of unique source paths and whether invalid entries were
encountered; that count is not an index coverage measurement. `provider_status` reports `start_on: semantic_query`: inspection does not start clangd.
A `not_running` session before the first semantic query is expected.
`provider_status` is a non-blocking snapshot of the session and last observed clangd index activity. One continuous stdout reader handles responses, progress notifications and server progress requests even while the session is idle. Public requests remain serialized; only the expected response ID is retained. The existing 4 MiB frame bound remains, and progress-token bookkeeping is bounded. An observed progress end still does not establish full project coverage or an atomic source snapshot; `observation_may_be_stale` remains conservative.

A separate reader continuously drains stderr into a private tail of at most 8192 bytes. `stderr_bytes` and `stderr_tail_bytes` expose counts only, and `reader_running` reports reader liveness. Source contents and raw log bytes are not exported through these status fields. This prevents clangd's diagnostic pipe from filling and blocking indexing. Refresh, timeout and shutdown stop the child and join both readers before destroying its pipes. Request/reply writes are serialized with progress acknowledgments; no replacement parser or background tool executor is introduced.

The host-owned file-watch service is backend-neutral and can be shared by
multiple consumers registered for the same canonical project root. Linux uses
recursive inotify watches; other platforms use bounded polling, and polling
also reconciles Linux snapshots periodically. It watches C/C++ source and
header files plus common build inputs, while skipping `.git`, build, cache and
agent data directories. It does not follow symlinks. New directories, atomic
renames, deletions, branch changes and inotify queue loss are handled as file
events or a request for reconciliation. Callbacks run outside watcher locks.

When clangd has a document open, source changes are sent as versioned LSP
`didChange` notifications and deletion closes the document. Other watched
files are sent through `workspace/didChangeWatchedFiles`. A delivered event
means only that the host observed and forwarded a file change; it does not mean
clangd's asynchronous project index has completed. `code.inspect` reports the
watcher backend, whether reconciliation is needed, and the latest observed and
consumer-acknowledged change generations. A pending delivery does not imply
clangd has consumed the change, and neither acknowledgement nor delivery proves
background indexing has completed. `index_coverage` remains `unknown`. `code.refresh`
schedules filesystem reconciliation, validates and publishes a configured
compilation database, and stops the current clangd session so the next semantic
query starts it with current inputs. It does not launch CMake or compile.

`diagnostics.compile_commands_source` and
`diagnostics.compile_commands_destination` are optional host-owned paths. The
source may be a JSON file or its containing directory. On change, the host
validates the bounded compilation database and atomically publishes it to the
destination; invalid input leaves the previous working copy in place. If no
destination is set, `diagnostics.compile_commands` is used. A configured source
can live in a build tree excluded from recursive project watching because it is
registered as an explicit file. Changes to CMake or other build inputs set
`compile_commands_may_be_stale`; the host never generates build commands.
When a configured source cannot be published, semantic queries can use the
last validated destination while `compile_commands_sync_error` and the stale
flag report the failure. `code.refresh` itself reports the failed publication.
`code.inspect` can report whether a requested source has an entry in the
selected database, including `false` when it is known to be missing.

For example, an agent host can keep its reusable clangd database outside a
frequently rebuilt checkout:

```json
{
  "diagnostics": {
    "semantic_backend": "clangd",
    "compile_commands": "/home/agent/agent-data/clangd",
    "compile_commands_source": "/home/agent/llama/build-agent-vulkan-cozo/compile_commands.json",
    "compile_commands_destination": "/home/agent/agent-data/clangd/compile_commands.json"
  }
}
```

The remote Codex/MCP client remains an ordinary client of the existing
llama-agent MCP server; watcher ownership and configuration belong to that
server or daemon host.
Clangd's background index persists under the compilation database directory's
`.cache/clangd/index` when writable and is reused across process restarts.
`diagnostics.semantic_request_timeout_ms` bounds an individual clangd request
(default 180000, range 100–180000 ms); the host tool budget also applies. A
multi-request operation can take longer than one request, and its outer budget
is checked separately. Index contents depend on the build configuration and
do not prove that every translation unit has been indexed.
For an unhinted symbol search with an explicit readable compilation database,
the provider opens one authorized translation unit to trigger clangd's own
background project indexing. Queries can return before the index is ready.

Backlog: propagate one shared operation deadline and cancellation through MCP,
the tool queue, multi-step code operations and in-flight clangd requests. The
current independent limits do not guarantee a hard end-to-end time bound.

## Provider boundary and source positions

`agent-clangd-projection` normalizes LSP locations and incoming/outgoing calls
before exposing them to tools. Incoming calls obtain their selected target;
outgoing calls obtain their selected caller. Call-site ranges are retained as
line-and-column spans in the relationship provenance references.
Symbol selections use `selectionRange` (or `targetSelectionRange` for links),
and file URIs are encoded/decoded before checking the host repository boundary.
External locations and malformed entries are excluded with incomplete coverage.
The shapes follow the [LSP call hierarchy contract](https://github.com/microsoft/language-server-protocol/blob/gh-pages/_specifications/lsp/3.17/language/callHierarchy.md).

All positions are one-based. Semantic results declare `column_encoding: utf-16`;
text fallback declares `column_encoding: utf-8-bytes`. An explicit semantic
column is honored; an ambiguous repeated symbol requires a column. The source
text used to locate the symbol is also the text supplied to clangd. Reopening a
changed file sends `didChange`; compound open/query operations are serialized.
At most eight source documents of up to 4 MiB each are retained by the session.
Failed sessions are closed and may be initialized again on a later request.

Coverage remains separate from truncation: excluded or invalid entries can make
`complete` false while `truncated` remains false. The adapter preserves provider
limitations. `code.calls.count` counts projected unique directed relationships;
`provider_count` records the number returned by the provider. The result limit
applies across both call directions. Legacy diagnostics callbacks remain bound
independently from canonical code callbacks.

## Workflows

The starter bootstrap package defines:

- `workflow://code/overview` for bounded repository orientation and capability
  reporting.
- `workflow://code/entry-point-investigation` for selecting a definition and
  inspecting its immediate semantic call neighborhood.

Their blueprints are `code-overview-v1` and
`code-entry-point-investigation-v1`. Both workflows preserve source locations,
provider limitations and the distinction between text matches and semantic
relationships. `code.impact` is optional and is used only when `code.inspect`
reports bounded semantic call support. The package parser rejects duplicate JSON
object keys so that required procedure lists and other contracts cannot be
silently replaced during import.

## Source-bound development evidence

`repository.snapshot` captures the current Git revision and a bounded manifest of tracked
and non-ignored untracked files. The manifest points to immutable scoped resources for
each file's exact bytes and mode. A complete `code-source-snapshot.v1` can be supplied to
`workspace.patch`, `development.build` or `development.test` through
`source_snapshot_ref`. The host verifies that a patched file still matches the selected
baseline. After the final patch, capture a new snapshot and supply that post-change
snapshot to build and test operations; the pre-change snapshot only identifies the
baseline and cannot demonstrate regression safety of the patch. The host verifies and
materializes the selected snapshot under `/workspace/source` before invoking the target. Incomplete snapshots are retained for
inspection but rejected for mutation binding or materialization. Successful patches
retain an immutable `workspace-change-receipt.v1` with before/after hashes and applied
operations.

With host resource storage configured, development runs retain a
`development-execution-receipt.v1` resource and bounded stdout/stderr resources.
Existing profiles without resource storage can still execute without inputs, but cannot
provide retained verification evidence or consume source snapshots. The receipt binds the logical target, selected
configuration/filter, terminal status, runner identity, usage and source manifest hash
when a snapshot was supplied. This proves which source bytes were staged, not that every
acceptance criterion passed, and does not by itself pin external dependencies, generated
inputs, build images or compiler/toolchain state. `code.impact` also remains a bounded
semantic call-neighborhood projection rather than complete change-impact analysis.

Repository mutation and sandbox materialization share the typed source-snapshot validator
under `common/agent/sandbox/source-snapshot.h`. It validates JSON types, paths, file counts,
sizes and identities before host adapters perform resource reads or filesystem effects.
Execution artifacts remain available on both successful and failed results. Output storage
failures are recorded explicitly in the receipt and never reported as complete evidence.

## Presentation and current limits

`code.impact` returns `continuations` with a reason and an `arguments` object
that can be passed directly to another `code.impact` call for a bounded or
failed branch. If a provider fails after relations
have already been collected, the response keeps the graph, marks it incomplete,
and reports bounded safe `provider_failures`; a failure on the initial request
still returns the ordinary tool error. Continuations do not guarantee that the
remaining graph is complete or that a failed provider will succeed on retry.

`code.calls` and `code.impact` include a `relationship` visualization projection in their results.
The runtime validates visualization projections against the shared contract
and forwards only that projection in the completed tool event; it does not
expose the full tool result in the event stream. The web client renders it with
the domain-neutral `RelationshipGraph` component in the assistant turn. Research
uses the same component through a thin semantic wrapper. Completed graph events
are scoped to the current session and deduplicated by delivery sequence. This is a
transient presentation: it is not yet a persisted code-analysis artifact and
cannot be reopened independently of the chat turn. Source locations refer to
the host's current repository state; results do not yet pin a commit or content
snapshot, so they should not be treated as revision-stable evidence.

The current provider offers symbol navigation, references and one-hop call
hierarchy; `code.impact` composes bounded repeated call-hierarchy requests and
does not add a deeper semantic index or analysis engine. It does not yet provide
AST/CFG/data-flow analysis, external-effect classification, a persistent code
index, binary analysis, symbolic execution or dynamic sandbox evidence. Those require
separate host-bound adapters and evidence contracts; they must not be inferred
from a call graph.

## Review verification status

Deterministic contracts cover raw LSP call shapes, encoded paths, symbol positions,
call-site ownership and repository boundaries. Adapter contracts cover canonical
seed handling, repeated call-site provenance, self-calls, node and depth limits,
malformed names, projection coverage, response bounds and preserved provider
failures. Bootstrap contracts verify the code overview's complete procedure list
and installed workflows, and reject duplicate package keys. Frontend contracts
cover shared rendering, session isolation and duplicate event delivery. Run the
focused contracts with CTest (`test-tool-adapters`, `test-agent-bootstrap`,
`test-agent-code-projection`) and the web graph tests with
`npm test -- --run src/components/code-analysis-graph.test.ts` from the web client.
These contracts do not establish model or browser smoke coverage.

`repository.diff` compares tracked changes with HEAD. An optional repository-relative
`path` limits the result, and `include_untracked: true` adds bounded previews of
new files. `truncated` and `omitted_files` report incomplete output; binary and
non-UTF-8 untracked files are identified without exposing their bytes.

### Repository observations

`code.inspect` and canonical `code.symbols`, `code.references`, `code.calls` and
`code.impact` responses include a `source` observation before the query and a
`source_after` observation afterwards. Available Git observations contain the
canonical local repository ID (`id`, the Git common directory), checkout root,
HEAD (`revision`), branch, requested location, local-change flag and Unix
observation time. Failure to inspect Git produces `status: unknown` and does
not prevent an otherwise authorized analysis. `revision_unchanged_during_query`
compares HEAD before and after; it does not promise an atomic content snapshot.
`source_files` adds bounded observations for returned paths, with an explicit
truncation flag. Dirty worktrees are identified rather than hashed.

The response also retains the provider's available status: compilation-database
configuration and stale/sync diagnostics, file-watch generations and last
observed index activity. A database source count, delivered file event or ended
progress notification never establishes complete semantic index coverage.
Use these observations to qualify results and to populate graph `sources`;
verify source contents when stronger evidence is required.

### Optional reading context

`repository.search` and `workspace.search` accept `context_lines` from zero to
five (default zero). Matches retain `preview` and add `preview_truncated`.
With nonzero context, a `context` object contains numbered lines around the
match, `start_line`, `end_line` and an explicit truncation flag. Preview and
context line text is capped at 256 UTF-8 bytes without splitting a character.
Context uses the existing search result budget; narrow the query or reduce
context when the response reports partial coverage.

`code.symbols` retains provider-reported `container_name` and `detail` when
available. A file hint allows the provider to reuse that file's document AST
for namespace/class context and detail. `detail` is the provider's declaration
or type label; it is not a reconstructed source declaration. Missing metadata
is omitted. Text matches do not acquire semantic metadata.

`code.references` accepts `include_context` (default false). When enabled, each
reference includes up to two source lines before and after its position and
`context_status`. The semantic provider also queries document symbols once per
returned file to identify an enclosing function, method or constructor by its
reported source range. `enclosing_function` is an object or null;
`enclosing_function_status` distinguishes `found`, `not_reported` and
`unavailable`. Text fallback uses `unavailable_text_fallback` and never guesses
functions from braces or names. Supplementary analysis is bounded to 16 files;
source reads are capped at 512 KiB per file and the excerpt cache retains at
most 4 MiB of line text. Missing files or exhausted context budgets do not remove
references. Large enriched responses drop optional context from the end and
mark it `omitted_output_budget`, preserving the reference locations. Base
results can still require a lower `max_results` under existing output limits.
These additions do not improve or establish project-wide index coverage.

The extended reference contract is opt-in through `include_context: true`; the
ordinary result remains compact. The clangd client advertises hierarchical
`DocumentSymbol` support. If a provider nevertheless returns flat
`SymbolInformation`, the reported function range is used and its projected
position is marked `position_kind: range_start`; it is not a name position.

## Change impact brief

`code.change_impact` is a read-only member of `developer-read` and `code-analysis`, available through the same native registry and MCP projection as other code tools.

```json
{"path":"src/example.cpp","symbol":"execute_plan","line":42,"column":1,"intent":"Modify execution behavior","max_depth":2}
```

`path` and `symbol` are required. Locations use one-based lines and UTF-16 columns. Without an explicit line, the brief proceeds with relationship analysis only when a complete semantic symbol result identifies exactly one matching definition in the requested file. Text fallback does not resolve identity. Intent is returned unchanged for model interpretation and never selects host behavior.

The host composes existing read adapters using the same repository root, scope and providers. It collects symbol definitions, references, bounded call relationships, a target excerpt, graph node/edge candidates and bounded symbol text matches under `tests`. Each retained observation records its tool and arguments. Graph proposals and text test candidates are observations, not verified contracts, test coverage or safety conclusions. `contracts` remains empty when no authoritative contract extraction is available.

The brief limits each caller/callee traversal to 12 nodes and 16 edges, references to 16, graph nodes to two and outgoing graph edges to four per node. At most 12 subqueries are attempted and 48,000 bytes of observations retained. The shared deadline prevents starting further subqueries; an active provider call retains its own timeout and cannot be forcibly cancelled by this composition. Provider errors and budget omissions appear in `knowledge_gaps`. Partial results never assert complete project coverage. Tests elsewhere than `tests` are an explicit coverage gap.

The target file is read before and after collection using the repository adapter's exact-byte SHA-256, together with Git observations. `target_content_unchanged_during_query` requires matching hashes and observed Git revisions. This detects endpoint changes but does not establish an atomic snapshot or bind a semantic index to those bytes; `coverage.revision_bound` remains false. Retained child observations preserve their own source metadata. Do not interpret stable HEAD or a dirty-worktree flag as proof of stable contents of all related files.

The model interprets the returned evidence and identifies invariants. The tool does not execute tests, modify files, promote graph proposals or declare a change safe. Existing development and comprehension-refresh workflows remain separate explicit actions.

Change-impact traversal collects callers before callees with separate per-direction budgets (12 nodes and 16 edges each). This prevents outgoing library calls from consuming the caller budget; it does not guarantee complete incoming coverage. Each affected symbol records its discovery direction and evidence reference. The top-level `sections` array exposes child completeness, truncation, limitations and continuation arguments. Partial child coverage is also listed in knowledge gaps. Graph discovery searches the file basename and retains only exact repository-path matches before expanding saved relations; broad rejected candidates remain visible only in raw discovery evidence. Test candidates combine bounded symbol text matches with semantically resolved references located under `tests`, with their evidence references. Neither source establishes behavioral test coverage.

## Development evidence tools

`development.test_select` assembles model-selected test candidates discovered through repository/code analysis or the existing research workflow. Supply `changed_files` and optional `candidates`, each with `name`, repository-relative `path`, one-based `line`, `reason` and retained `evidence_refs`. The tool labels their origin as model-proposed and does not claim to validate the referenced evidence or relevance. A candidate is retained even without an execution route. Optional `execution_target` is checked against host-registered targets; this does not grant execution authorization. Host `source_paths` mappings are returned separately as `host_source_suggestions`, not used as the boundary of test discovery. Requests without candidates remain valid and return any optional host suggestions. Historical results do not verify current changes.

Host configuration can add optional source mappings to existing `sandbox.development_targets` entries:

```json
{"agent-contracts":{"build_program":"cmake","build_arguments":["--build","build"],"test_program":"ctest","test_arguments":["--test-dir","build"],"source_paths":["common/agent","tools/agent"],"test_filters":{"contracts":["-R","contract"]}}}
```

This snippet illustrates the target entry only. Ordinary host sandbox policy and test execution authorization still apply. Existing configurations without `source_paths` remain valid and supply no mappings.

`diagnostics.failure_summary` accepts `receipt_ref` and optional `previous_receipt_ref`. References must resolve under the current resource authority to retained `development-execution-receipt.v1` resources with development receipt metadata/lineage. It reads at most two retained output resources of 64 KiB each per receipt and reuses compiler and failure-group parsers. It compares normalized retained diagnostics, source snapshots, target, configuration and filter. A missing snapshot is not a matching context. Output size is bounded; oversized inputs or summaries fail explicitly. Missing diagnostics are not proof of repair, and stream order does not identify a root cause. Hypothesis synthesis remains model-owned. Crash artifacts are not executed or reanalyzed here; native crash analysis remains a separate tool.

`code.contracts` collects separately labeled `declaration_candidates`, `assertion_candidates`, `validation_candidates`, `language_constraint_candidates` (lexical `requires` observations), `documentation_candidates` and `test_assertion_candidates`. The legacy `contract_candidates` union remains available. When clangd returns a hierarchical document-symbol range, `function_scope` records its one-based UTF-16, end-exclusive extent. The collector reads at most 200 lines from that function, with a second read for endpoint hash comparison. Missing, ambiguous or capped extents remain explicit; the bounded fallback excerpt is not a full-function result. `include_documentation` defaults to true and collects adjacent comment candidates from at most eight preceding lines. `include_tests` defaults to false; enabling it adds existing semantic references and bounded text search under `tests/`, without caller traversal or graph lookup.

These categories describe observed source evidence, not verified behavioral invariants. Assertion and bounded `if`/`return` or `throw` recognition is lexical; complex syntax, macros and inactive compilation branches can limit precision or recall. Test assertions are candidate evidence near returned test references, not proof of coverage. Source endpoint hashes are not an atomic snapshot. Clangd function scope does not imply a complete project index.

For `code.change_impact`, `include_tests=false` skips dedicated test discovery; ordinary semantic caller relationships can still include test files. `include_excerpts` defaults to true for legacy JSON and false for `output_format="compact_dsl"`. Compact mode deduplicates test candidates by path/line while retaining semantic/text provenance, groups identical index statuses, and links coverage details to the retained evidence resource. Opting into excerpts adds a bounded target excerpt and available test excerpts. The existing shared flat DSL renderer remains the only renderer; `resource_ref` and `raw_dsl_ref` preserve collected evidence and the full DSL. Disabling acquisition of test context cannot create excerpts in those resources later. Neither tool executes code or tests.

All three tools are included in the `developer-read` and `code-analysis` profiles. Hosts with explicit custom capability lists must opt them in. The native registry supplies the same implementation to MCP; no new execution authority or workflow engine is added.

## Observed index status and compact impact results

Code inspection, symbols, references, calls and impact expose the same additive
`index_status` observation. `state` is `indexing`, `starting`, `idle`,
`not_started`, `needs_refresh`, `unavailable` or `unknown`. It is derived from
provider progress, session and synchronization observations. Concurrent index
progress tokens remain active until all observed index tasks have ended.
`idle` means the observed work ended; it does not certify complete indexing.
`coverage` remains `unknown` for the current clangd provider, and
`result_may_be_incomplete` remains true even for an empty successful result.
`retry_recommended` is a hint for active/starting indexing, not authorization for
an automatic retry loop. Existing results are returned without waiting for full
indexing. Use source search or a later bounded query when relations are missing.

`code.change_impact` accepts `output_format: "compact_dsl"`; omission or `"json"`
preserves the inline JSON result. Compact mode requires the existing resource
store. It retains the full bounded JSON observations and a full relationship DSL
as ordinary scoped resources, returning actual `resource_ref` and `raw_dsl_ref`
handles plus a smaller DSL view. These handles use the existing resource authority
and paging rules. No alternate store, parser, permissions or execution path is
introduced. A missing store fails explicitly before collection; JSON remains
available without a store. Resource-write or rendering failures do not produce
invented resource handles.

Rendering extends the shared flat DSL component in `tool-schema-compact.cpp`:
`common_render_flat_tool_result` uses the same flattening, quoting and
`x-agent-flat` directives as tool calls. The result variant preserves empty arrays,
untyped objects and literal `$` values. Change-impact supplies structured view
values and schema annotations; it does not implement its own DSL grammar. The
existing plan-observation renderer shows this view within its normal evidence
budget, escaping context delimiters and retaining a resource continuation when
lines are omitted.

```text
result! code.change_impact
schema: impact.v1
target: F1
symbol: F1 update_state src/state.cpp 42 1 project git_attribute:linguist-vendored
symbol: F2 execute_plan src/runtime.cpp 80 1 project git_attribute:linguist-vendored
call: F2 F1 project static_call e4 ["src/runtime.cpp#L92C5-L92C17"]
```

Aliases are local to one view. Source identity, observed revision, index status,
coverage gaps, test candidates and child continuation counts remain visible.
The resource contains full retained child observations and continuation arguments;
`complete=false` is preserved. The view cannot recover relationships omitted by
the upstream query/node/edge budgets.

Library grouping uses Git's explicit `linguist-vendored` attribute, queried through
the existing bounded repository subprocess path. `set`/`true` identifies a library;
`unset`/`false` identifies project ownership. Missing metadata stays `unknown`.
Project and unknown relations precede library details; compact mode reports the
omitted library count and points to full evidence. This repository declares
`vendor/** linguist-vendored` in `.gitattributes`; the implementation has no fixed
vendor-directory or function-name list. Ownership metadata affects presentation
only, never authority, evidence truth or execution eligibility.

The functional smoke also checks the MCP boundary for reading issued resources.
HTTP registration converts an unchanged native model-only input projection back
to its canonical catalog schema, matching the existing stdio surface. Thus the
model's `resource.read(id=r1)` aliases remain in the model runtime, while an MCP
client uses `resource.read(uri=...)`. Profiles, risk flags and scoped resource
read authority are unchanged. A provider with a different schema is preserved.

## Cross-file reference verification

`test-agent-clangd-protocol` exercises stderr flooding, idle progress acknowledgments, unrelated response IDs, timeout, malformed output, EOF and subsequent session restart with a fake server. `test-agent-clangd-reference-smoke` uses real clangd on three small translation units and a header. It requires both cross-file callers, rejects an unrelated overload, repeats with a fresh session and checks that persistent index shards exist. Missing clangd produces an explicit skip (77), never a passing empty result.

The source-scoped cache and full MCP transport observations are recorded in [the reference investigation](validation/code-references/README.md). Early empty or definition-only results remain incomplete observations while indexing; they are not converted to semantic text-search results.


### Multiline guard and declaration documentation follow-up

Contract validation candidates now recognize bounded `if` guards whose condition and direct `return`/`throw` span multiple lines, with or without braces. Each result preserves `source_range` and the retained `source_lines`. Comment and literal text is masked before matching. The scan is limited to 16 lines/4096 bytes per guard; limits are reported in `validation_scan`. Nested blocks are left unclassified rather than attributing a lambda/loop/nested branch exit to its parent. This remains lexical evidence, not an AST or control-flow proof.

`code.symbols` optionally accepts `include_declarations` (default false). It resolves at most four symbols through clangd `textDocument/declaration`, accepts Location and LocationLink responses, and retains only repository-local links. Missing/unsupported, invalid/outside, and capped results have explicit per-symbol statuses. Ordinary symbol requests do not add this lookup.

`code.contracts` opts into those links only when `include_documentation` is enabled. It reads adjacent source material at the implementation and at up to two distinct linked declaration locations using the existing scoped repository reader. It does not guess header filenames or match overloads by name. `documentation_sources`, candidate paths/lines, evidence references and `documentation_declaration_status` distinguish implementation observations from linked header observations. Up to eight preceding lines are retained at each location; larger comment blocks may remain partial. Header reads are not an atomic multi-file snapshot.

## Shared language-server providers

The host uses a shared LSP transport, session and bounded code projection in `tools/agent/code/agent-lsp-*`. Existing `agent-clangd-*.h` names are source compatibility facades; there is one implementation. CLI, daemon, stdio and project-source assembly use the same provider construction seam. Clangd retains its compilation-database synchronization and index cache. Rust and C# profiles do not require a compilation database.

An approved project analysis profile selects `clangd`, `rust-analyzer` or `csharp-ls`. Executables come from host diagnostics configuration (`clangd_executable`, `rust_analyzer_executable`, `csharp_ls_executable`); model arguments cannot launch arbitrary programs. `semantic_backend: "auto"` or `"lsp"` enables registered project profiles. Legacy clangd configuration remains accepted. Profiles remain scoped to the existing namespace, project, source and analysis-profile identity. Mixed-language projects can register multiple profiles; ambiguous selections require an explicit profile.

The session negotiates UTF-16 positions, document synchronization and advertised server capabilities. Unsupported operations return `tool.code.unsupported_feature`, rather than a successful empty relationship set. `code.inspect` does not start a server: capabilities can be `not_started`, and an initialized server's unsupported features are reported individually. Index coverage remains unknown; initialization or a successful query does not prove complete coverage. Server configuration and workspace-folder requests are answered from host-owned configuration. Server-requested workspace edits are rejected.

Rust project settings disable build scripts, procedural macros and check-on-save. C# uses its configured solution; a selected `.csproj` is wrapped in a deterministic single-project solution in the existing private host cache. Source files are not changed. Extra analyzers and metadata URIs are disabled. Language servers can still invoke their project-loading toolchains; source authorization is not an operating-system sandbox. Only authorized project files are exposed through code results. Generated or external virtual documents are not automatically exposed.

File subscriptions include language source files and project manifests. Manifest changes invalidate the session and require reconciliation; no implicit project build is claimed. `code.refresh` schedules restart on the next semantic query. Build/test execution and compiler-log parsing remain independent host capabilities: adding a language server does not automatically add Cargo/.NET execution profiles or complete diagnostic parsers.

### Optional syntax evidence

`LLAMA_AGENT_CODE_SYNTAX=ON` enables a Tree-sitter adapter behind the existing `code.contracts` interface. It requires the system Tree-sitter development library (0.25 or newer). C++, Rust and C# generated parsers are fetched at configure time from content-hashed releases; `FETCHCONTENT_SOURCE_DIR_AGENT_GRAMMAR_CPP`, `_RUST` and `_C_SHARP` can point to prepared sources for offline builds. Ordinary builds default to syntax support off and do not fetch grammars.

Syntax analysis is bounded to 4 MiB, a parser time budget, bounded traversal and 64 candidates per category. It reports function extents and syntax assertion/early-exit candidates, excludes nested functions, and records the source content hash. Syntax candidates do not prove control-flow reachability, active compilation, macro expansion or behavioral invariants. `syntax_analysis` preserves parser availability, error state and limitations. Rust/C# never silently reuse the C++ lexical contract rules. Missing parsers leave an explicit incomplete result; documentation and test evidence remain separate.

Syntax function selection uses one-based UTF-16 line/column positions. If several matching functions remain, such as overloads on the same line without a column, syntax analysis reports `ambiguous_function` and does not choose one arbitrarily.

### Provider responsibility boundaries

Host construction and callback binding live in `tools/agent/host/agent-code-provider-bindings.*`. CLI, daemon, stdio and registered project profiles use the same launch configuration builder and tool-binding function. The caller still owns source authorization, profile selection, canonical path checks and source/provider identity. The builder receives host-owned executable settings; profiles cannot select executables. The historical projectless configuration remains an explicit clangd-only compatibility route, not a second language runtime.

`agent-lsp-project.*` owns server-specific project inputs: language IDs, watcher selection, manifest restart classification, compilation-database normalization/publication and a bounded authorized index seed. Only the clangd project path reads or publishes a compilation database. Rust/C# clear those fields and do not inherit Clang build-metadata staleness. The shared `agent-lsp-provider.*` owns query ordering, watcher reconciliation and session restart; `agent-lsp-session.*` owns subprocess and LSP transport. The project adapter issues no LSP requests. No plugin registry, workflow or knowledge store is added.

DocumentSymbol function extents identify the actual server (`clangd.documentSymbol`, `rust-analyzer.documentSymbol` or `csharp-ls.documentSymbol`). Server identity is passed explicitly into the shared projection. Older `agent-clangd-*` headers and host `clangd_provider` members remain compatibility facades; new host code uses the generic provider type. Existing diagnostics configuration names and serialized compilation-database/refresh fields remain accepted. Generic transport errors no longer misidentify a Rust/C# server as clangd. Existing clangd timeout classification remains stable.

`test-agent-code-provider-seams` checks construction, binding, metadata isolation, bounded index seeding and provenance without launching a language server. Its `-no-clang` companion compiles the actual host seam without Clang's feature macro and links only the shared LSP library, proving Rust/C# selection does not require the Clang host gate. This is a focused feature-gate check, not a complete separate build with every Clang option disabled. Real Rust/C# smokes check caller and symbol scope provenance, and the project-source HTTP/stdio/Cozo-restart smoke checks it through both host entry points.

Verification for this responsibility split is recorded in [the refactor report](validation/lsp-provider-refactor/README.md).


### Windows paths and source projections

Windows LSP locations can use a different drive-letter spelling or directory
alias from the host repository root. Repository containment compares directory
identities on Windows and reconstructs the authorized relative path under the
host root. It does not authorize paths through a case-folded string prefix;
existing case-sensitive directories and links outside the root remain subject
to the same identity checks. Generated file URIs use canonical filesystem paths,
and enclosing-function lookup compares authorized relative locations rather than
raw URI spellings. Controlled compilation-database fixtures use canonical source
roots so clangd can match its document paths to compilation entries.
Source line projections omit CRLF terminators;
retained resources and source hashes still refer to the original file bytes.

Contract evidence collection publishes new top-level fields after traversing the
evidence array. Inserting a key into an `ordered_json` object during that traversal
can relocate the owning object and invalidate its iterators. The adapter regression
test forces object capacity exhaustion before collection, independently of platform
allocation behavior, and checks that all evidence and assertion candidates survive.

Transport smoke tests receive their binary directory from CMake target generator
expressions, including the selected Visual Studio configuration. Their stdio
reads use bounded pipe readers that also work on Windows, where `select` accepts
sockets rather than ordinary process pipes. Rust smoke discovery checks that
`rust-analyzer --version` works, since a rustup shim may exist without the actual
component. The Windows package workflow provisions stable Rust, rust-analyzer
and rust-src for the language smoke. The GDB ELF-core capture smoke is Linux-only;
Windows native-crash/CDB contracts remain separate tests.
