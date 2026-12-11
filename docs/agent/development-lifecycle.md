# Current execution model

Host lifecycle adapters are shared capabilities across authorized project sources.
Use development.build with a host adapter target, a source-relative unit, and a
source_snapshot_ref. Configuration and optional CMake configure preset are run
choices, not source-registration changes. Existing source authorization and
operation policy still apply. Legacy saved project specifications remain usable.
See [responsibility corrections](configuration-responsibility-review.md) for the
corrected analysis, compatibility and current limits. Historical implementation
slices below describe their original contracts, not prerequisites for this path.

# Source-bound project establishment

The `project-establishment-v1` blueprint in the existing starter library composes orientation, creation/adoption, verification and reporting. It uses existing source authorization, interaction, workspace.patch, snapshots, development.build, deliberate/research and phase review. It does not create a new workflow engine or execution grant.

## Execution seam

`scripts/agent-development-lifecycle.py` is a host-profile driver. Install it inside the configured execution environment (for example `/opt/llama-agent/agent-development-lifecycle.py`) and approve a source-scoped development target through existing host configuration. Merely discovering a manifest or loading the blueprint does not install or activate a profile. No daemon or production configuration is changed by this delivery.

Example `sandbox.development_targets` entry for an operator to review:

```json
{
  "cmake-lifecycle": {
    "build_program": "python3",
    "build_arguments": ["/opt/llama-agent/agent-development-lifecycle.py", "--system", "cmake", "--source", "/workspace/source", "--work", "/workspace/writable/lifecycle", "--configuration", "Debug"],
    "source_paths": ["CMakeLists.txt"],
    "working_directory": "/workspace/source",
    "max_timeout_ms": 600000
  }
}
```

Use `cargo` or `dotnet` for the other adapters and supply the correct source paths. The selected project source must explicitly allow the configured profile. The execution image needs Python and the matching toolchain. The script is trusted host code outside the model-controlled source snapshot. Run `development.build` with that profile and a complete post-change `source_snapshot_ref`. The enclosing development receipt binds the source and execution; the JSON in stdout supplies configure/build/test outcomes. A build tool invocation here deliberately runs the whole lifecycle. Do not follow it with an unrelated test call expecting the same generated tree.

Each ordinary tool execution has its own operation workspace. The driver preserves that contract and runs all three stages inside one operation, copying the immutable staged source into the writable directory. Source and work must be separate, work must be empty and source symlinks are rejected. Generated files cannot silently leak between operations. It stops at the first unavailable, failed or timed-out stage and returns a nonzero exit. The outer host timeout still bounds the complete operation; each inner stage also has a timeout.

Commands use argument vectors and execute under the existing host policy. Build manifests execute project code, including during configuration. Cargo uses offline mode; .NET restore uses an empty local feed. These options are not a security boundary: network isolation remains the host's responsibility, as does approval of dependency acquisition. CMake projects can request external dependencies; an unavailable dependency is a failure, not permission to change network policy.

## Discovery and evidence

`development.discover` now supplies deterministic `lifecycle_candidates` for detected build systems. These have `requires_host_profile` status, not executable commands. Existing execution_profiles remain the source of actual configured routes. Discovery remains read-only and root-bounded; it does not start compilers or install tools.

The driver obtains generated CMake targets through File API and Cargo package targets through metadata. These are partial inventories. .NET individual test discovery and full workspace scheduling are not implemented; explicit nested manifest selection is supported. Successful test invocation alone does not establish a nonzero test count, passing acceptance criteria or coverage. CTest rejects an empty test suite. .NET projects without a functioning test adapter must not be reported as verified tests merely because `dotnet test` exits zero.

The result schema is `development-lifecycle.v1`: build system, configuration, overall process status, ordered stages with exit status/timing/bounded output tails, optional partial target inventory and explicit limitations. Full stage logs and result.json remain in the operation writable directory; stdout is retained by the existing execution receipt/output path. This delivery does not add separate artifact retention for those local log files.

## Initial slice and follow-ups (historical)

The first slice supports root-level, dependency-free projects and Debug/Release. The existing patch contract can create root-level project files. Nested directory creation, arbitrary templates and project generators are not introduced. A missing profile must be reported and proposed for operator configuration; runtime approval/persistence of newly discovered execution profiles is not implemented. There is no separate configure tool or cross-call build-state cache.

Contract/functional CTests create disposable CMake, Cargo and .NET projects and check successful chains, dirty-state rejection, compile failure, test failure and configuration failure. The .NET fixture explicitly supplies a VSTest MSBuild target that runs the compiled assertion executable; it requires no external test packages. This proves lifecycle propagation, not compatibility with every .NET test framework. Missing toolchains produce skip 77. These are model-free driver tests, not a Luna or daemon end-to-end establishment proof.

## Validation

The CPU/Cozo/ccache daemon and affected test targets built successfully. All seven CTests passed without skips: tool adapters, tool catalog, bootstrap, template library, and CMake/Cargo/.NET lifecycle smokes. See `validation/development-lifecycle/ctest.txt`. Each functional smoke checks the successful chain plus dirty-state rejection, configure failure, compile failure, test failure and unavailable executable. No production service was restarted and no Luna establishment run is claimed.

## Project-owned specifications (current)

This slice supersedes the earlier runtime-registration and root-only limitations. It adds `development.profile.propose` for an existing source. Inputs are `source_id` and `spec` with exactly `id`, `adapter_profile`, `system`, `unit` and `configuration`. `unit` is a normalized source-relative manifest path; it may be nested. No program, command, environment or free-form argument field is accepted. `project.sources.list` exposes compatible `lifecycle_adapters` with their IDs and systems. Host adapters opt in by declaring exactly these build arguments:

```json
["/opt/llama-agent/agent-development-lifecycle.py", "--system", "cargo", "--source", "/workspace/source", "--work", "/workspace/writable/lifecycle"]
```

The host supplies the Python program, execution environment, policy and limits. Project specifications append only the validated unit and Debug/Release configuration; inherited free configuration/filter aliases and test commands are cleared. Project profile IDs cannot collide with host profiles. Existing static profiles remain supported unchanged.

The proposal uses the existing host-only project-source registry and existing authenticated source approval endpoint. It returns `proposal_id`, registry `revision` and `pending_approval`. Approval replaces the source registration while preserving its source ID. It does not create another repository or another storage system. Source-list proposals show the full updated registration and typed specification for review. A model tool cannot approve it. The proposal and approval revalidate the manifest and save its whole-file hash. Ordinary reads remain available when a profile becomes stale; profile metadata reports unavailable, and execution fails. The execution snapshot must include the same reviewed manifest hash, preventing an old or substituted snapshot from bypassing the guard.

Profiles are reconstructed from persisted source records and the currently configured host adapter on each source binding. Removing the source revokes all its project profiles; removing or changing the compatible host adapter makes the route unavailable. Updating a profile uses another proposal with the same profile ID. Per-profile delete UI is not added in this slice. Execution still requires the source's ordinary policy and any configured operation approval; profile approval is not an execution grant.

Discovery now scans up to 2048 entries and five directory levels, excludes symlinks and common generated directories, and returns a candidate for each manifest. These are manifest candidates, not a fully resolved workspace/dependency graph. The driver accepts `--unit`, copies the complete source snapshot, and starts the chosen unit inside that copy. .NET receives the explicit project/solution path, so adjacent projects are not selected implicitly. Cargo may resolve its containing workspace according to Cargo semantics. Multi-target selection, arbitrary configuration names, dependency acquisition and complete individual-test enumeration remain open.

Validation of the project-specification slice: CPU/Cozo/ccache daemon build passed. All seven CTests passed without skips: tool adapters, catalog, project sources, bootstrap, and nested CMake/Cargo/.NET lifecycle smokes. Registry contracts check pending-versus-approved authority, preserved source identity, persisted manifest guards, changed-manifest rejection, unavailable host adapters, scope isolation and snapshot-required execution. Driver tests retain the configuration/build/test failure cases for nested units. Results: `validation/development-lifecycle/project-specs-ctest.txt`. A daemon-restart/UI approval smoke and a Luna full-chain run have not been performed for this slice.

## Inventory coverage and missing prerequisites

Starter v58 adds the reusable `prerequisite-establishment-v1` procedure and blueprint. Project establishment references the procedure in the existing plan. Missing prerequisites can lead to alternatives, a reviewed project-profile proposal, or a concrete environment/adapter establishment proposal. The proposal records evidence, alternatives, selected environment, installation/configuration changes, dependency and access needs, effects, verification/recovery and the unresolved decision or authority. Existing document/artifact tools can retain the proposal; no new store or execution permission is introduced. User choices use interaction.request. Installation and host configuration execute only through existing authorized operations; when no such operation exists, the prepared proposal names that limitation rather than claiming establishment.

Inventories now expose per-section coverage. `project.sources.list` reports source-page completeness, a complete inventory of compatible configured adapters for the caller, and runtime readiness as `not_checked`. `development.discover` keeps the bounded manifest scan incomplete, reports the configured route inventory for the selected source/caller as complete, and leaves physical environment readiness unprobed. An empty complete route or adapter list establishes absence within that scope; it does not establish that no physical build environment exists. Missing fields are unknown. Adapter lists, project specifications, coverage and limitations are declared in model result schemas and preserved by the compact projection. This slice does not change reflection retry control or continuation budgets.

Validation of inventory/prerequisite changes: CPU/Cozo/ccache daemon and affected targets built successfully; tool adapters, catalog, project sources and bootstrap CTests passed (4/4). Tests cover actual empty adapter inventory with complete scoped coverage, unprobed environment status, complete configured-route versus incomplete manifest coverage, model schema retention and compact DSL rendering for empty/populated lists and nested project specifications. Package parsing verifies starter v58 and the added method/procedure. See `validation/development-lifecycle/prerequisite-contracts-ctest.txt`. A new Luna run has not been performed for this slice.

## Adapter and result cleanup

New host profiles declare `lifecycle_system` as `cmake`, `cargo` or `dotnet`, and place their trusted driver invocation prefix in `build_program`/`build_arguments`. For example, `build_program: "python3"`, `build_arguments: ["/opt/llama-agent/agent-development-lifecycle.py"]`, and `lifecycle_system: "cargo"`. Host target resolution supplies the standard system/source/work arguments. A project specification adds its reviewed unit and configuration. Existing seven-argument driver profiles are recognized by one compatibility function used by inventory and execution. Static build and test commands retain their existing resolution.

Lifecycle build requests carry a host-owned result schema identifier into operation review and execution. The retained development receipt and model result include the bounded parsed `lifecycle` report. Missing, truncated or malformed reports produce `lifecycle_error`; process completion alone does not establish lifecycle stage verification. Failed lifecycle executions retain the structured receipt in their immediate failure output as well as existing resource evidence.

The existing source approval view now displays the proposed unit, adapter and configuration, and labels replacement proposals as project execution-profile updates. Approval still binds the registry revision and reviewed proposal. No additional storage or approval endpoint is introduced.

## Effective execution availability

`development.discover` separates `configured_adapters` from `available_adapters`.
The latter contains only routes whose build tool is exposed by the caller's final
native tool view, whose sandbox backend is configured, and whose operation policy
is `allow` or can request trusted host review. `execution_availability.status`
is one of `allowed`, `approval_required`, `denied`, `backend_unavailable`,
`tool_unavailable`, `approval_unavailable`, or `unknown`. A missing host projection
is unknown, not an execution grant. Configured backend availability does not prove
that the image, executable or toolchain can run; environment readiness remains
unprobed. `project.sources.list` annotates configured adapters with the same view.

A host lifecycle adapter is invoked through `development.build` with `unit` and
`source_snapshot_ref`; it already runs configure, build and test. Calling it
through `development.test`, or omitting those required lifecycle arguments, is a
validation failure. Invalid options for a configured operation, including an
invalid source-relative manifest path, are repairable validation failures. Unknown
targets and operations absent from the host configuration remain policy failures. Source selection cannot weaken a parent operation review or caller
ceiling. Discovery and questions never authorize execution.

For local web tests, configure the Docker backend with a Docker-compatible Podman
executable and a prebuilt development image containing the trusted lifecycle driver.
Use a network-disabled, bounded `developer-build` class with workspace-write mounts
and a read-only container root. The local launcher template now selects that
backend, retains project-scoped stores, asks before workspace patches, and allows
sandboxed build/test. Only toolchains verified in the image should be advertised.
No automatic dependency installation or host-command execution is introduced.

The common observation compactor retains bounded scalar status fields and scalar
array prefixes at its depth limit, without traversing deeper containers. This
keeps execution availability visible to planning while preserving field, item and
string limits. Mixed arrays stop before a nested container so positions do not
shift. See [policy and local sandbox validation](validation/local-policy-sandbox/README.md).


## Offline Rust and .NET SDK image

`docker/agent/local-lifecycle.Dockerfile` extends a local Ubuntu development
image with Cargo/Rust and .NET 8. Build it from the repository root:

```sh
podman build -f docker/agent/local-lifecycle.Dockerfile \
  -t localhost/llama-agent-dev:lifecycle-rust-dotnet .
python3 scripts/agent-sandbox-sdk-smoke.py --output /tmp/agent-sdk-smoke
```

The default parent is `localhost/llama-agent-dev:lifecycle-local`; override
`BASE_IMAGE` with a compatible Ubuntu image containing Python and the existing
development utilities. Package acquisition occurs during image construction.
The SDK's MSTest template is restored into the image's read-only NuGet cache;
its generated project file is available at
`/opt/llama-agent/lifecycle-examples/Cached.Tests.csproj`. Treat that file as the
source of compatible cached package versions. New dependencies require separate
image preparation; project execution remains offline.

The image sets both the environment home and root's passwd home to a temporary
writable directory. .NET native named mutexes resolve the latter; changing only
`HOME` or `DOTNET_CLI_HOME` is insufficient with a read-only root filesystem.
This does not require making the root filesystem writable or enabling execution
on `/tmp`.

Select this image in the existing sandbox execution class and declare shared
`cargo` and `dotnet` lifecycle adapters, using the same trusted driver prefix
as the CMake adapter. Projects supply their source snapshot, manifest unit and
configuration; SDK installation is an operator capability, not a per-project
command configuration.

The standalone smoke uses network isolation, read-only source/root mounts,
noexec temporary storage and bounded CPU/memory/process resources. It runs real
Rust unit tests and MSTest discovery: two passing tests per language, followed
by an intentionally faulty implementation whose test stage must fail. This
checks SDK readiness and failure propagation. Luna source creation, host review,
snapshot binding and final evidence consumption are separate integration checks.

Local SDK, failure-propagation and Luna integration results are recorded in
[the Rust/.NET validation report](validation/rust-dotnet-lifecycle/README.md).

Compiler evidence, receipt-based reproduction, repair methods and interactive DAP debugging are described in [development diagnosis and debugging](development-debug.md).
