# Workspace change groups

`workspace.patch` accepts either the existing `path` plus `operations` shape or a `changes` array of one to eight file changes. Each change contains a relative `path`, `operations` and, for an existing file, `based_on` bound to the prior read result's `read_ref`. Legacy API callers can still supply an exact `expected_hash`. A new file must still be absent and use exactly one `create_file` operation. Mixed single-file/group requests and duplicate resolved paths are rejected. Only one authorized project source is involved. Optional group `source_snapshot_ref` is checked for each file through the existing snapshot validator.

Each original and prepared file is limited to 128 KiB. Preparation reuses the ordinary line-operation engine and newline handling. No file is written until all changes are valid. The existing per-source write mutex serializes host patch calls in this process.

A single prepared operation binds the source, root, arguments, file contents, content hashes and effective policy. The existing trusted review UI shows complete before/after texts with a filename separator for every member. Its existing 24 KiB presentation budget applies to the whole group; oversized ask proposals fail rather than hiding changes. No paging is implemented in this version. All inputs are revalidated on resume, before dispatch and again before each publication. `allow`, `ask` and `deny` remain the host's policy.

Publication uses the existing per-file atomic writer sequentially. This is not a filesystem-wide atomic swap. A retained preparation journal holds before/after images; subsequent immutable journal resources record published members. If a normal publication failure occurs, earlier writes are restored in reverse order only after their current bytes still match the host's prepared after-image. Restoration of created files removes only a matching published file. A detected external change is preserved and produces `partial`. A completed rollback produces `rolled_back`; `applied` and `unchanged` are successful outcomes. A preflight conflict or denial is a structured failure before writes. Journals and final receipts use existing authorized resource storage.

The group receipt records the group fingerprint, planned file hashes, observed final states, recovery outcomes, publication error, journal references and any first-party approval. Large before/after images remain in the retained receipt and journal; the immediate result returns compact file records and the receipt URI. If final receipt persistence fails after publication, the failure explicitly says publication finished; it must not be interpreted as no change.

Guarantees are limited to this host's controlled flow. Uncooperative external writers can race between a comparison and a filesystem write. Process/machine crashes, resource-store failures and filesystem failures can leave a partially published group; the journal provides evidence for manual recovery, not an automatic crash-replay mechanism. No automatic replay is introduced. Rename, file deletion, binary files and cross-repository groups are not supported. New parent directories are not created by this contract.

After `applied`, subsequent build/test verification should use a new repository snapshot. A change receipt is execution evidence, not proof of correct code or passing tests. Model reflection does not independently reapprove host gate decisions.


## Verification

The CPU/Cozo adapter, catalog, daemon and web targets built with ccache. Adapter and catalog contracts plus the existing single-file and new group daemon/web smokes passed (4/4). After final group validation and provenance changes, adapter and group web checks passed again (2/2). Logs are retained under `validation/workspace-groups/`.

The adapter checks a two-file application, a conflict in the second file before any publication, duplicate paths, injected publication failure with rollback, and preservation of an external edit with a partial result. The group web smoke runs the production daemon, source authorization, interaction store, native patch and resource store. Only model generation is scripted. It verifies two-file review material, approval, rejection, cancellation, changed input, reattachment, duplicate approval and Cozo restart. The existing single-file chain also remains passing. No live Luna group evaluation, cross-process atomicity or automatic crash recovery is claimed.


## Luna evaluation

An isolated `gpt-6-luna` run requested one reviewed change group for two existing text files, followed by reads. Luna selected `repository-change-v5` and proposed a single `workspace.patch` group. Its first seven-step proposal was regenerated into five steps; both proposals bound `expected_hash` to `$alpha_before.project_source.hash` and `$beta_before.project_source.hash`, which are not present in the workspace.read result. Runtime binding failed before patch dispatch with `tool argument binding JSON pointer was not found: step=step_2 pointer=/project_source/hash`. The task failed; no review appeared and both independent file checks remained `language=unset`.

This confirms that Luna can express the group shape, but the live end-to-end group scenario did not pass. The invalid source/hash binding and lack of recovery require separate investigation. The run used one route-selection and two planner calls, with 10,892 reported prompt tokens and 634 completion tokens. Counts include cached prompt tokens and are not a cost estimate. This single run does not establish typical behavior. The private trace is retained under `/tmp/agent-interaction-followup-luna-bvvvl1k3/daemon.log` while available; the isolated services were stopped. No production service was restarted.

## Host-owned read evidence

Use `based_on: "$read.read_ref"` for each existing file, where `read` is a prior `workspace.read` or `repository.read` step. Each file needs its own read reference. The model chooses the read evidence; it does not calculate or copy a hash. New files still use `create_file` without prior read evidence.

Reads retain a small immutable receipt in the existing authorized resource store. It binds the canonical source root, source identity, relative file path and whole-file SHA-256 from the same byte snapshot as the returned lines. A range read does not imply the model inspected the entire file. Patch preparation verifies the host provenance, access scope, file identity and current bytes. Stale or mismatched evidence fails before review/publication; read again before retrying. Existing review and post-review revalidation remain in force.

The canonical API retains `expected_hash` for older callers. The model input schema exposes `based_on` instead. A deployment without a resource store can still use the legacy canonical API but cannot issue read references.

Validation of read evidence: CPU/ccache build passed; `test-tool-adapters`, `test-tool-catalog`, `test-agent-web-review-chain` and `test-agent-web-review-group` passed (4/4). Contracts cover stale evidence, wrong-file evidence and successful per-file references. Catalog tests preserve visible lines/paging and hide hash fields from the model projection. Both web smokes use read references, including separate references for the two group members. These smokes use scripted inference; the real Luna evaluation has not been rerun after this change.

## Creating project directory trees

Publication creates missing parent directories through the shared atomic file
writer, after validation and any required host approval. This supports a new
manifest and nested source files in one group, such as Cargo.toml and src/lib.rs.
Preparation does not create directories. Rollback restores/removes published
files conditionally; empty newly created directories can remain after a failed
publication. Directory metadata is not part of the file rollback contract.
