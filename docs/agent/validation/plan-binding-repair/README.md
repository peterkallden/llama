# Plan binding repair and retained snapshots

The runtime formerly returned immediately when a tool argument's JSON pointer
could not be materialized. It now records that failure through the existing
validation-repair path before dispatch. The failed pointer's parent fields are
reported without their values. Restricted argument review also receives bounded
successful observations; otherwise it could not recover adapter IDs and resource
URIs that already existed in the plan.

Complete repository snapshots can be offered as frozen inputs across successor
plans through the existing prior-evidence view. Host checks include resource read
authority, manifest SHA-256, snapshot schema/completeness and current source
registration. The planner gets up to eight retained snapshot identities before
bounded source context. Aliases remain local; later plans use issued resource
URIs. Snapshot reuse does not establish working-tree freshness.

The planner is told that reasoning steps expose summary and optional next_action,
not invented structured fields. Discovery explains that candidate unit and
available_adapters provide separate project and execution selections.

## Verification record

The isolated Podman driver run passed configure, build and test, with CTest 1/1.
It used the same read-only root filesystem, network=none, tmpfs, source/writable/
artifact mounts, CPU/memory/PID limits and lifecycle driver as the agent backend.
See podman-lifecycle.json. This verifies container mechanics, not model planning.

Initial live runs reached argument repair, then were interrupted by an expired
credential. The existing environment reference was refreshed without storing
credentials in test artifacts. Subsequent runs exposed the integration failures
below; these failed runs are diagnostic evidence, not successful model tests.

## Follow-up after credential refresh

Fresh environment startup restored inference access. Luna corrected the adapter
and nested unit, then exposed a second seam: it copied a snapshot's short resource
ID into source_snapshot_ref. That field had not used the existing model-resource
resolver, so source binding rejected it. The correction now resolves that field
against candidates projected from retained snapshot observations. Unknown names
remain invalid; no URI prefix is guessed and no scope is widened. Runtime JSON
contracts cover known IDs, sN handles and unknown/removed resource candidates.


## Native snapshot URI compatibility

The next live run corrected adapter, unit and snapshot selection. It exposed
that development.build accepted only legacy resource:// references while the
native store issues agent-resource://resource/ URIs. The same mismatch existed
in the single-file patch snapshot guard. Both guards now admit the native URI
form as well as the legacy form; the existing store and source authorization
remain responsible for resolution. The adapter regression checks the native
form and rejects an unrelated HTTPS reference.

## Host execution seams reached by the live test

With URI selection repaired, policy correctly rejected an empty operation ID.
Host assembly read the ID from the same request moved in another argument;
argument evaluation could move the string before reading it. Assembly now copies
the ID before moving the request. Unspecified memory and process limits also use
the selected host policy defaults before validation; explicit requested limits
remain subject to validation.

The next live attempt reached manifest materialization and rejected the native
file-resource URI form inside the manifest. The common snapshot contract now
owns URI recognition for build, single-file patch and manifest file entries.
Legacy resource:// references remain accepted. Native agent-resource://resource/
references are accepted and unrelated HTTPS references are rejected. Resource
resolution and per-source authority remain in the resource store and caller.

## Persistent operation isolation

A process-local execution counter restarted at zero while project workspaces
survived daemon restart. A new execution therefore collided with staged files
from an older operation. Development operation IDs now include a process epoch
(time plus random nonce) followed by the counter. Collision checks remain strict;
existing files are never silently overwritten. A contract test verifies repeated
identical development requests receive distinct operation IDs.

The `complete-result` diagnostic run failed on that collision. Its later reading
of an older successful receipt did not establish success for the current request,
and the runtime ultimately returned a budget-limited failure. That run is not
counted as a passed end-to-end test. Current-source/receipt identity must be
checked alongside the model's narrative.

## Final verification

- CPU/Cozo/ccache daemon and affected test targets built successfully.
- Six focused CTests passed (0 failed): method phases, runtime JSON, chat routing,
  tool rounds, plan JSON and tool adapters. See `ctest.log`.
- The isolated `explicit-unit` Luna/web/Podman run returned `ok=true`,
  `limit_reached=false`, and an accepted final report. The prompt explicitly
  identified `nested-luna/CMakeLists.txt` and unit `nested-luna`.
- The current `development.build` operation completed against snapshot
  `resource-419`; receipt `resource-423` identifies that snapshot and stdout
  `resource-422`. The inspected stdout hash matches the receipt. Configure,
  build and test each exited 0; CTest reported 1/1 passed. The command confirms
  the nested source directory, rather than the root fixture. See
  `luna-nested-lifecycle.json` for sanitized evidence.
- No source modifications or dependency installations were performed by Luna.
  Dependencies were already present in the isolated local test image.

The preceding `operation-epoch` run also repaired an invalid `/snapshot_ref`
binding through the normal argument-repair path and completed a lifecycle call.
It ultimately failed: it selected the root unit and attempted a denied standalone
test target. The explicit-unit success does not erase that failure or establish
reliable autonomous nested-unit selection. The final review correctly refused
to attribute root results to the requested nested project.

Cross-plan snapshot visibility and binding isolation have deterministic contract
coverage. The successful live test verifies the snapshot-to-execution-to-report
path, not every cross-session/restart retention case. Output inspection required
several model rounds even after complete stdout was available; further context
compaction/phase-efficiency work is separate from the corrected reference and
execution contracts. No production service was restarted and nothing was pushed.
