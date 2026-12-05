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

The driver obtains generated CMake targets through File API and Cargo package targets through metadata. These are partial inventories. .NET individual test discovery and nested/multi-project selection are not implemented. Successful test invocation alone does not establish a nonzero test count, passing acceptance criteria or coverage. CTest rejects an empty test suite. .NET projects without a functioning test adapter must not be reported as verified tests merely because `dotnet test` exits zero.

The result schema is `development-lifecycle.v1`: build system, configuration, overall process status, ordered stages with exit status/timing/bounded output tails, optional partial target inventory and explicit limitations. Full stage logs and result.json remain in the operation writable directory; stdout is retained by the existing execution receipt/output path. This delivery does not add separate artifact retention for those local log files.

## Supported first slice and follow-ups

The first slice supports root-level, dependency-free projects and Debug/Release. The existing patch contract can create root-level project files. Nested directory creation, arbitrary templates and project generators are not introduced. A missing profile must be reported and proposed for operator configuration; runtime approval/persistence of newly discovered execution profiles is not implemented. There is no separate configure tool or cross-call build-state cache.

Contract/functional CTests create disposable CMake, Cargo and .NET projects and check successful chains, dirty-state rejection, compile failure, test failure and configuration failure. The .NET fixture explicitly supplies a VSTest MSBuild target that runs the compiled assertion executable; it requires no external test packages. This proves lifecycle propagation, not compatibility with every .NET test framework. Missing toolchains produce skip 77. These are model-free driver tests, not a Luna or daemon end-to-end establishment proof.

## Validation

The CPU/Cozo/ccache daemon and affected test targets built successfully. All seven CTests passed without skips: tool adapters, tool catalog, bootstrap, template library, and CMake/Cargo/.NET lifecycle smokes. See `validation/development-lifecycle/ctest.txt`. Each functional smoke checks the successful chain plus dirty-state rejection, configure failure, compile failure, test failure and unavailable executable. No production service was restarted and no Luna establishment run is claimed.
