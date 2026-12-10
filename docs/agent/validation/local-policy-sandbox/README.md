# Local workflow policy and sandbox validation

## Corrected boundaries

- Discovery projects the caller's final native tool view instead of treating a
  configured adapter as an execution grant. Configured routes remain visible
  separately from routes usable under allow or trusted host review.
- Explicit deny tools are absent from model candidates. Read-only callers and
  source rebinding cannot regain a parent-denied operation. Missing trusted review
  is reported as approval_unavailable. Execution still applies the existing gates.
- A lifecycle adapter uses development.build with a source-relative manifest unit
  and source_snapshot_ref; it already runs configure, build and test. Wrong
  lifecycle arguments are validation failures, not project-policy denials.
- Invalid options for a configured operation, including an escaping or malformed
  unit path, are repairable validation failures. Unknown targets and unconfigured
  operations remain non-retryable policy denials. Validation grants no authority.
- The existing observation compactor retains bounded scalar leaves at the depth
  limit. It does not expand deeper containers, enlarge item/field/string bounds,
  or shift mixed-array indexes. Otherwise the new policy status disappeared before
  reaching the model, despite being present in the raw discovery response.

## Local web configuration

The existing local template at ~/scripts/llama-agent-web-config.json was backed up
and updated without restarting an ordinary service. Its all-configured profile
explicitly uses workspace.patch=ask, development.build=allow and
development.test=allow. No global default was changed for other profiles.

The Docker-compatible backend uses /usr/bin/podman and the pre-existing local
image, tagged localhost/llama-agent-dev:lifecycle-local. Developer execution has
network=none, a read-only container root, workspace-write mounts, 2 CPUs, 2 GiB,
256 processes and a 10-minute maximum. Only CMake is configured; the image does
not contain Cargo or dotnet. The driver's hash matches the branch source.
See local-web-settings.json for the credential-free settings subset.

The launcher retains its normal checkout and local GPU settings. The command in
~/scripts/llama-agent-web-README.md selects this integration checkout and its
CPU/Cozo build for Luna tests. The template is applied on the next launcher start;
it does not rewrite a running daemon's effective configuration. Keys stay in the
existing local environment handling and are not included in these artifacts.

## Model-free checks

Seven focused CTests cover native provider exposure, catalog compatibility, routing,
argument repair, source rebinding and adapter contracts. Negative cases include
read-only callers, explicit deny, unavailable backend/review, malformed lifecycle
arguments, unknown targets and unconfigured operations. No Docker/Podman process
is started by the negative host-assembly cases.

## Functional evidence and limits

The isolated test uses fresh projects, project-scoped resources, Cozo stores,
the web adapter, Luna HTTP inference and the actual Podman backend. It supplies
an explicit nested manifest; automatic nested-unit selection is not evaluated.
No model policy approval is synthesized and no source changes or installations
are requested. Results must be matched to the current snapshot and receipt.

The first run passed the lifecycle but exposed that policy details were omitted
by compaction. The second run demonstrated visible policy fields and passed after
argument repairs; it also exposed the old host classification of an invalid unit
as a policy rejection. That second negative path now has direct regression
coverage. Both intermediate records are retained and are not substituted for the
final canonical-manifest run. The test prompt was corrected to name the manifest
as the unit, not its containing directory.

The final canonical-manifest run returned ok=true and limit_reached=false.
Configure, build and test each exited 0; CTest reported 1/1 passed. All seven CTests
passed after the host classification change. See ctest.txt and
luna-web-podman.json. The visible-policy run supplies model-visible-policy.txt;
the canonical run supplies canonical-run-routing-view.txt.
The stdout resource is independently read through the authorized, read-only web
API when the model uses projected receipt details, and its hash is checked against
the receipt. A passing CTest invocation does not establish broader test coverage.

The canonical run used the correct manifest unit and had one repaired dataflow
binding, followed by a successful lifecycle execution. A final presentation-only
fallback adds the same derived execution status to each candidate's existing
summary. Its regression case uses the actual denied inventory under the tight
observation limits, so the status survives even when the entire nested object is
removed. This fallback is model-free verified; it does not change execution or
increase context budgets.

The isolated services were stopped after verification. The local web template
remains prepared for the next local start. No ordinary service was restarted and
nothing was pushed. These tests validate the local path, not every custom profile,
remote deployment or toolchain.

## Authenticated caller ceiling

The daemon's real tooling resolver reproduced a separate integration error:
request.allow_policy_gated_writes=false was overwritten by the selected profile's
allow default. The native provider's direct context tests alone did not catch
that earlier host-resolution seam. See caller-ceiling-before.txt for the failing
regression before the fix; no write operation was executed to reproduce it.

The daemon now narrows a per-call copy of the selected existing profile when an
explicit caller ceiling forbids writes. It reuses the configured or built-in
profile and preserves its members, capability filters, network choice and review
map. Unspecified local policy remains unchanged; write authority cannot override
a restrictive profile. Tests cover a false request ceiling, a false override of a
true request, an authorized caller, and a restrictive profile with a true caller
ceiling. Later calls use the original configured profile, not a mutated shared
policy. No new policy store or model-controlled authority field is introduced.

The canonical Luna run covers the authorized local web profile. The final caller
ceiling repair is separately verified by the real daemon tooling regression,
including its authorized positive case; no additional model run was needed for
that isolated false-ceiling branch. The baseline regression was confirmed with
read=1 and patch=1 under the old daemon resolver, then the corrected source was
restored and rebuilt before the seven passing checks.
