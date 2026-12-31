# File record datasets

File record datasets expose selected authorized files through the existing dataset
and resource interfaces. Files remain on disk. Cozo and SQLite store descriptors
and opaque references, not an imported copy of the log. Explicit materialization
is a separate, bounded operation.

## Tools

`dataset.open` takes `paths` (1–16 source-relative regular files), an explicit
`parser_profile`, and the ordinary optional `source_id`. Discover authorized
sources with `project.sources.list` and paths with `workspace.list`. Paths cannot
escape the source root. The host resolves source identity and rechecks access on
subsequent queries and record reads.

Profiles are `lines`, `jsonl`, `java`, `dotnet`, and `rust`. JSONL requires object
records; malformed JSON is reported with a total rejection count and up to eight examples. The multiline profiles retain continuation
lines, causes, inner exceptions and backtraces as one record. They are declared
rules, not universal format detection: interleaved or unrecognized formats can
have ambiguous boundaries. The last multiline record remains provisional until
a following event closes it. Choose another profile by reopening the files.

`data.query` retains its existing `dataset`, `where`, `select`, and `limit`
arguments and adds file-source controls:

| Argument | Meaning |
| --- | --- |
| `window` | `head` (default) or `tail`, applied **after** filtering |
| `context_before`, `context_after` | Neighboring records around matches, each 0–20 |
| `max_scan_bytes` | Per-call scan budget, default 8 MiB, maximum 64 MiB |
| `max_scan_rows` | Per-call record budget, default and maximum 100,000 |
| `cursor` | Host-issued continuation; omitted query arguments are inherited |
| `poll` | With an exhausted cursor, inspect appended data once without waiting |

Default match limit is 50; maximum is 1,000. The combined match/context budget
`limit * (context_before + context_after + 1)` cannot exceed 4,096 references.
Input file order and record order determine ordering; timestamps are not globally
sorted. The scan has a five-second ceiling. Query row payloads are bounded to
24 KiB inside the 64 KiB tool result budget; excess rows have a continuation.

Canonical predicates and the existing bounded filter expressions are normalized
by the shared dataset argument normalizer. Comparisons require compatible
numeric or string types. JSONL fields are top-level fields, not JSON paths.
Sorting, distinct, offsets and direct aggregation or joins are rejected on the
stream. Streaming arguments are rejected on other dataset kinds.

A query returns positional `rows` mapped by `columns`, plus record references,
file/byte/line positions and explicit completeness flags. Long field previews
are shortened to 256 bytes; fields are bounded to 32 per record. Read
`record_complete`, `text_complete` and `field_projection_complete` before treating
a preview as the full record. `source_record_complete` separately states whether
the parser observed the end of the source event.

`dataset.record` takes `dataset` and a host-issued `record_ref`. It returns exact
original text and the source range. Follow `next_cursor` with the same dataset
and record reference until `record_complete` is true. Fragments are at most
16 KiB, shortened further to bound JSON escaping, and preserve UTF-8 boundaries.
Fragment completion means the referenced snapshot was fully read; inspect
`source_record_complete` to distinguish a still-open source event.

## Continuation and coverage

`continue_cursor` means more scanning or buffered result rows remain.
`poll_cursor` is available only after the snapshot is exhausted and buffered rows
are consumed. Query semantics cannot change within a cursor; start a fresh query
for a different predicate or projection. Scan budgets may change. A tail result
from an interrupted scan is only a tail of the scanned intervals; continue to the
snapshot end before calling it the tail of the selected files. Tail candidates
and context survive scan-budget boundaries.

`ranges` describes this call; `coverage_ranges` accumulates the cursor's scanned
intervals. `complete`, `scan_truncated`, `result_truncated`, `exhausted`,
`provisional`, `rejected` and `stop_reason` distinguish coverage, output paging,
invalid records and open events. Do not equate zero returned rows with proof that
nothing exists outside these intervals.

Parsing retains at most 256 KiB per record. An oversized record cannot silently
produce a negative filter result: it is reported with a reference for fragmented
inspection. This is a bounded parser, not an arbitrary-size JSON engine.

Polling revisits each file from its last consumed position and rereads an open
final event. Rotation, truncation below a cursor snapshot, prefix replacement,
and ordinary same-size rewrites require reopening. File identity, prefix hashes,
and bounded record hashes detect changes, but these are not immutable filesystem
snapshots and do not guarantee detection of every concurrent append-and-rewrite
pattern. Read stable files when reproducible evidence is required.

Opaque references live in the existing scoped resource store and are bound to
the issuing dataset and operation. Arbitrary paths, invented references, references
from another dataset and revoked source authority are rejected. The host keeps
path containment, source scope, parser identity and cursor state out of model
control.

## Explicit bounded snapshots

To use ordinary aggregation, statistics, sorting or joins where supported by the
selected backend, the host may explicitly call `data.query` with
`materialize:true` and a new `result_dataset` URI under
`dataset://agent/turn/<current-turn>/...`. Publication uses the existing data-store
ingestion seam and retains parent lineage. It requires a complete single-call
snapshot with no truncated previews, provisional records, or continuation cursor.
Materialization arguments remain host controls, as for other dataset kinds; they
are not added to the model input schema. Partial head/tail pages are rejected. File data is copied into storage only for
this explicit operation. The resulting materialized dataset uses the normal
backend analysis path; the source files remain unchanged.

## Workflows and discovery

The bootstrap package registers:

- `log-analysis-v1` blueprint → `workflow://logs/inspect@v1`: choose or discover
  files, open a declared parser, query records, continue bounded scans or poll,
  assess coverage, and answer or hand off to record inspection.
- `log-record-v1` blueprint → `workflow://logs/record@v1`: read an issued record
  and continue fragments before answering.

File browsing is an optional workflow capability; profiles without `workspace.list`
can still open explicitly selected authorized paths.

The `log-record-evidence-v1` procedure explains coverage and evidence requirements.
The host carries the original query observation across the terminal workflow
choice, so the next workflow receives actual dataset evidence instead of only a
choice receipt. These are generic file-record workflows; they contain no source
or task-specific routing.

## Validation

`test-file-record-source` covers parser boundaries, source ranges, filtered
head/tail and context, budget continuation, tail retention, UTF-8 fragments,
append polling, rotation, truncation and path escape.
`test-file-record-tools` exercises real native adapter registration, scoped opaque
references, source revocation and explicit snapshot analysis against Cozo and
SQLite when enabled. The ordinary flexible-workflow package and routing tests
validate integration with the existing orchestrator. Model smoke results are
reported separately from these deterministic checks.

A traced Luna run and the deterministic results are recorded in
[the validation report](../research/2026-12-30-file-record-datasets.md).

The model-free MCP transport check is registered as `test-file-record-mcp-cozo`
and/or `test-file-record-mcp-sqlite` for enabled backends. It can also be run with
`scripts/agent-file-record-mcp-smoke.py <server-binary> --backend cozo --output <directory>`.
It uses the actual server, isolated stores and real fixture files; no generated
tool responses or model API are involved.

## Following an identifier

Use data.query with correlation_id to select records whose message contains the
literal identifier. For JSONL fields use correlation_field, for example trace_id;
this uses exact field equality. This does not infer related IDs or causal links.
The same filters must be retained when continuing next_cursor or polling. Use
record_ref with dataset.record for complete multiline text. Scan limits and
provisional records still apply; a bounded result is not proof of all matches.
