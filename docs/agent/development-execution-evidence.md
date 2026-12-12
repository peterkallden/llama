# Execution failure evidence and native crash receipts

The existing execution receipt and resource store are the evidence boundary. No
new failure database, debugger workflow engine or execution permission is added.
The model interprets observations; the host retains bytes, validates identity,
checks current resource scope and applies the configured debugger policy.

## Failure summaries and comparison

`diagnostics.failure_summary` accepts `receipt_ref` and an optional
`previous_receipt_ref`. Both must be retained development execution receipts in
the caller's current scope. It reports source/configuration, observed failure
categories, retained artifact links, bounded parser observations and gaps.
Categories distinguish compiler errors, assertion failures, timeouts, crashes
and other text-classified failures; they are not a root-cause ranking.

`failure:v1` comparison signatures preserve producer, severity, diagnostic code,
source filename, message/test name and assertion values. They exclude explicit
source line/column positions. A moved diagnostic therefore remains `persisting`,
while changing the file or expected value remains distinguishable. Original
records and source locations stay in retained logs. Text-only test examples are
compared before the older broad grouping normalization; the existing grouping
contract is preserved. Matching signatures do not establish matching causes.

Summaries read up to eight output/log resources, at most 32 KiB per resource and
128 KiB in total. Large logs use a tail range; a partial first line is discarded.
Oversized individual lines are omitted from text parsing. `evidence_sources`
records the resource URI, original size and actual byte range. Unavailable,
omitted or partial sources stay visible as gaps rather than failing the whole
summary. If expanded observations exceed the response budget, the summary keeps
source links and omits the detailed comparison. Absence of diagnostics in an
excerpt never proves a repair. Full logs may themselves be absent or omitted
when execution artifact retention limits were reached.

## Retaining execution artifacts

Backend `artifact://` handles describe workspace files, not durable bytes.
Before sealing a source-bound receipt, the sandbox helper imports bounded
regular files into the existing resource store. It rejects traversal, symlinks,
non-files and excess bytes/counts. Retained artifacts carry execution-artifact
provenance and SHA-256; receipts list their immutable URIs, names, sizes and
hashes. Artifact retention failures are recorded in the receipt. A successful
process with lost evidence is not returned as fully retained success.

Artifact collection runs on failed executions as well as successful ones in
Docker, LXC and Kubernetes; failure/timeout status is preserved. Timeout evidence
is best effort and may be partial. LXC's artifact mount follows the same
workspace-write semantics as Docker/Kubernetes. Live validation here uses Podman;
LXC/Kubernetes cluster behavior is not established by that validation.

The lifecycle driver retains configure/build/test logs in the artifact mount.
Its bounded evidence collector can recognize Linux little-endian ELF64 core
files and pair them with an unambiguous executable mapped inside the same
execution workspace. It retains the original executable, core and an adjacent
split `.debug` file when available, without rebuilding. Capture is limited to
4096 scanned files and four crash bundles, under a 16 MiB collector cap (with space reserved for manifests); the
execution artifact policy may further narrow retention. Unsupported,
ambiguous, redirected and oversized cores are reported as limitations.

The collector does not alter `core_pattern`, enable privileged containers,
request host dumps or rerun a failed test under GDB. A host using Apport or
systemd-coredump may produce no core inside the sandbox. The receipt then has
no usable crash bundle; use the existing controlled DAP reproduction if useful
and authorized. Container images must include the updated lifecycle driver and
`agent_development_evidence.py` module; the Dockerfile examples copy both.

## Receipt-bound postmortem analysis

```json
{"receipt_ref":"agent-resource://...","bundle":"crash-0.crash.json"}
```

`diagnostics.native_crash` selects the named bundle from that receipt. `bundle`
is optional only when exactly one bundle is available. It cannot be combined
with legacy `executable` or `dump` parameters. Each bundle is a retained artifact
with MIME type `application/vnd.llama-agent.native-crash-bundle+json`:

```json
{
  "schema":"native-crash-bundle.v1",
  "executable":{"name":"crash-0/program","sha256":"sha256:..."},
  "dump":{"name":"crash-0/core","sha256":"sha256:..."},
  "symbols":[{"name":"crash-0/program.debug","sha256":"sha256:..."}]
}
```

Every file must be listed in the same execution receipt. The host checks current
resource authorization, execution provenance, bounded size and actual hashes,
then materializes a private temporary tree. It passes only those retained files
to the existing configured GDB/CDB provider and removes the tree on success or
failure. GDB automatic script loading is disabled. Its quoted MI stream records are decoded before stack parsing; thread-info frames are not duplicated into the call stack. A debugger-reported binary
mismatch is a failure, not a successful summary. Ambiguous/missing bundle,
tampering and cross-project references fail before launching the provider.

The normalized result includes receipt/bundle/source/image provenance. An image
reference records configuration; it is not necessarily an immutable image digest.
Runtime libraries and source files may be unavailable, and symbol quality remains
a coarse existing estimate. This increment does not implement managed .NET dump
analysis or a complete deployment replay. The full dump is retained evidence,
not model context. `failure_summary` offers crash-analysis argument recipes but
does not execute the debugger automatically.

The legacy two-path form remains available for explicitly configured hosts.
Those parameters are repository-contained filesystem paths, not resource URIs;
they do not acquire receipt provenance retroactively. Live DAP sessions remain
separate and rebuild their retained source rather than inspecting original
postmortem bytes.

[Validation and repeatable commands](validation/execution-failure-evidence/README.md).

## Lifecycle failure recovery

Lifecycle adapters run configure, build and test through `development.build`,
with a discovered `unit` and an immutable `source_snapshot_ref`.
`development.test` is for test-only targets. Calling it with a lifecycle target
returns `tool.development.lifecycle_tool_conflict` (non-retryable `conflict`):
reflection must replan the operation rather than repair arguments for the same
tool. Missing unit/snapshot arguments on `development.build` remain validation
failures and use the existing bounded argument-repair path.

This distinction matters because argument repair intentionally binds the tool
identity. It cannot resolve an operation mismatch. The continuation guard still
rejects unchanged failed calls; no extra retries or execution permissions are
introduced by the recovery classification.

For non-validation operation failures, the bounded reflection replacement schema
pairs each registered tool choice with that tool's argument schema. The repair
must still replace a failed step, and an unchanged call is not a correction.
This preserves the same authorization and execution checks on the replacement.

Failed lifecycle executions retain a `receipt_uri` in their structured output.
Runtime records that output under `result` beside the authoritative `failure`
envelope, so diagnosis can read retained evidence even though the mandatory
execution step remains failed. Provider output cannot overwrite that envelope.
A red test is diagnostic evidence; it does not establish a successful repair.

The shared continuation context projects at most 1536 bytes of structured failed
result evidence per operation. Truncation/omission is explicit. This makes receipt
references available to planning and reflection while full log bytes remain in
the resource store. Neither receipt presence nor tool configuration establishes
that a test passed or a debugger session ran.

Large `code.contracts` evidence (over 32768 serialized bytes) is retained in an
issued JSON resource when a resource store is available. The response carries
function scope, coverage, a bounded candidate list, total candidate count and a
resource reference; candidate truncation is explicit. Smaller responses retain
the existing JSON contract. Exact repeated repository reads within one analysis
reuse collected evidence rather than consuming another acquisition slot.

`context.resolve` prioritizes explicit source sections over automatic graph
nodes and edges. A source that cannot fit is marked omitted with output-budget
reason and retains issued read references where available. `truncation_reasons`
distinguishes partial graph projection from requested-source output overflow.
Source references remain subject to normal scope checks.
Repository sources that exceed context budget can return a whole-line preview
with `projection: whole_line_preview`, SHA-256, issued `read_ref`, and
`next_start_line`. Completeness and continuation describe the returned source
range; previews never cut a line or an identifier. A source that cannot fit even
as a preview retains its issued read reference when available.

Lifecycle discovery resolves a compatible adapter only when exactly one adapter
is executable (allowed or approval-required) for a manifest. That candidate has
`adapter_selection: unique`, `target`, and `execution_binding` containing the
manifest unit and adapter target. Multiple adapters report requires_choice;
unavailable/denied adapters do not get an executable target binding. This is
identity resolution, not permission or selection of the user's project.

Model-facing resource.read/resource.inspect schemas project the issued resource
identities (handles, canonical URIs and known names), separately from evidence
IDs. A prior-step binding expression remains possible and must resolve through
the existing dataflow and scope validator. Evidence IDs are not converted into
resource IDs by spelling or numeric suffix. Inventories prioritize current
session descriptors and then acquisition time before assigning turn-local
handles; display ordering preserves each assigned handle and does not renumber
it within the request. Older authorized resources remain in the scoped inventory.

An unknown development target is a correctable validation error: discover the
source's executable candidates and use their issued binding. A known target
excluded by the source remains a non-retryable policy denial. Neither error
executes a command or expands source authority.

### Bounded planning and retained replay

Continuation slice size no longer adds replacement allowances to the new-step
capacity. A repair can replace a failed step when no addition slots remain;
otherwise the conservative slice bound prevents an unused repair allowance
from becoming extra additions. Preview validation remains authoritative.

The repository.snapshot result contract declares its resource_uri as a typed
resource reference. Models can bind the bare issued snapshot alias; the existing
host dataflow resolver selects its sole compatible output and rejects ambiguity.
Explicit pointers still undergo normal validation. This avoids guessed output
field names without introducing another snapshot lookup mechanism.

A source-bound build failure summary exposes debug_replay guidance when its
retained snapshot supports rebuild. It explicitly states that a preserved binary
is unnecessary and keeps adapter and program as unresolved caller choices.
The recipe grants no execution authority: debug.start reconstructs the lifecycle
under current source, sandbox and operation policy, and validates availability.

Observation compaction prioritizes receipt references and replay guidance alongside
session and resource identities. If array items are removed by depth or item
limits, projection_omitted_items records their counts by field. An empty projected
array with an omission count is not evidence that the source array was empty.
Consumers must still honor result_truncated and read retained sources for details.
