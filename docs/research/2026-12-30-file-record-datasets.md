# File record dataset validation — 2026-12-30

## Scope

Generic authorized file streams are integrated with the existing dataset tools,
resource references and workflow orchestrator. This report separates deterministic
contracts from a real model run. API and limits are documented in
[File record datasets](../agent/file-record-datasets.md).

## Deterministic validation

The focused CTest selection passed **17/17** tests. It includes both new file
record tests, flexible workflow formats/continuation/package/blueprints, tool
catalogue contracts, compact DSL, reflection, dataset grounding, chat routing,
synthesis state and plan context/store.

The native adapter test ran against **both Cozo and SQLite**. It checks virtual
descriptor registration, query normalization, full record retrieval, dataset-bound
opaque references, source revocation, rejected invented/transplanted references,
malformed descriptors and explicit bounded materialization. Querying the resulting
snapshot uses the existing backend. Aggregation is additionally checked on Cozo;
SQLite's existing backend does not implement aggregation.

The source test covers Java causes, .NET inner exceptions, Rust backtraces,
JSONL rejection accounting, filtered head/tail with context, cursor semantics,
scan and output paging, retained tail candidates across scan budgets, large-record
fragments, UTF-8 boundaries, append polling across multiple files, provisional
record completion, rotation, truncation after append and path escape.

The workflow contract test validates model argument fields against the actual
model-facing tool schema and checks that absent cursors/records cannot enable
those workflow choices. This specifically guards the integration failure found
while exercising the first real model run.

The daemon and MCP stdio server both built successfully. Two additional real
MCP transport checks passed, one per backend: published tool schemas, Java query
excerpt → full stacktrace read, filtered JSONL tail and append polling. The poll
returned only the appended event (`id:3`), not the earlier matching event
(`id:2`). These checks are registered in CTest and can be rerun through
`scripts/agent-file-record-mcp-smoke.py` without a model.

## Real Luna workflow

Configuration: the existing HTTP `luna` profile (`gpt-6-luna`), compact DSL,
deliberate mode, context budget 32,768 and tracing enabled. The local embedding
model runs separately. Adaptation capture was disabled for this controlled smoke.
The source was the authorized test fixture directory, not an uploaded simulation
of tool responses.

Input: [java.log](../../tests/fixtures/log-records/java.log), 669 bytes. Request:
find the event containing `Connection refused`, read the complete original
stacktrace including causes and locations, report its source range, and avoid
inventing a successful retry.

Observed successful native tool sequence:

1. `dataset.open`: `paths:["java.log"]`, `parser_profile:"java"`.
2. `data.query`: `where:[{field:"message",operator:"contains",value:"Connection refused"}]`,
   `limit:100`, with the host-bound dataset reference.
3. `dataset.record`: the issued record reference from the query, with the
   host-bound dataset reference. This followed the terminal choice from
   `workflow://logs/inspect@v1` into `workflow://logs/record@v1`.

The query scanned bytes `[0,669)`, returned one matching record, and reported:

| Observation | Actual value |
| --- | --- |
| Matching event lines | 2–11 inclusive |
| Matching event bytes | `[41,603)` |
| Query preview complete | false |
| Matching source event closed | true |
| Full record read complete | true |
| Query snapshot exhausted | true |
| Last source event provisional | true |
| Query complete | false |
| Rejected records | 0 |

The 256-byte preview did **not** contain the complete cause. Reading the original
record recovered `java.net.ConnectException: Connection refused`,
`InvoiceClient.connect(InvoiceClient.java:56)` and the remaining stack frames.
The final answer reproduced the complete event, correctly identified lines 2–11,
and stated:

> This establishes that the dispatch failed with a connection refusal. It does
> not establish whether a later retry succeeded.

The run completed successfully and its ordinary review accepted the answer.
It disclosed the provisional final log event instead of presenting the source as
fully closed. There were three actual tool calls, not repeated queries until a
favorable answer appeared.

Local full trace artifacts are under
`work/alc-workflow-verification-20261229/log-record-luna-smoke-v5` in the Codex
workspace. They are intentionally not committed: they include local runtime
configuration and full generation requests. The checked-in fixtures and
model-free tests provide portable reproduction of the underlying contracts.

## Failures found and corrected

- The first prepared smoke configuration used an object where `tools.providers`
  requires an array. This prevented daemon startup; no model behavior was measured.
- A test project scope did not match the authorized source scope. Source access
  correctly failed. The isolated test configuration was corrected; authorization
  was not weakened.
- The virtual descriptor initially lacked the required host read context. The
  adapter now supplies a scoped source-derived identity.
- Authorization initially passed a descriptor member by reference while the
  descriptor was reloaded. Copying the URI before reloading preserves the input.
- A later duplicate `data.query` model schema overrode the earlier streaming fields.
  The duplicate was removed and the added model fields now come from the execution
  schema. The pre-existing host-only materialization controls remain host-only.
- The isolated smoke had reduced Luna's context budget to 8,192. The conservative
  remote budgeting guard rejected argument preparation. The test was returned to
  the existing Luna profile's 32,768 setting; production defaults were not changed.

These failed attempts were retained as separate local artifacts. The successful
run was made after these concrete corrections.

## Boundaries of the evidence

The real model run validates one Java exception and the workflow handoff to a full
record read. .NET/Rust parsing, append polling, budget continuation and fragmented
reads were verified deterministically, not through separate model runs. This is
not a long-running filesystem stress test, a universal log format detector or a
proof of behavior across models. Concurrent arbitrary file rewriting still
requires stable source handling; the current identity/prefix/record checks do not
provide immutable filesystem snapshots.
