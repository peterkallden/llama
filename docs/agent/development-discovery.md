# Development discovery

`development.discover` is a read-only orientation tool bound to the selected authorized project source. It returns `development-inventory.v1`: metadata candidates, source-scoped execution-profile metadata, completeness and truncation flags, and explicit limitations.

The first version examines at most 256 entries in the source root, excludes symlinks, and recognizes CMakeLists/CMake presets, Cargo.toml, and .NET solution/project files. Paths are relative to the selected source. Entries are sorted. No configuration, language server, build tool, package restore or test process starts.

This is an inventory seam, not a target parser. Metadata candidates do not prove which generated targets or tests exist. The model can inspect them through existing repository tools and use development.test_select for evidence-backed candidates. Existing development.build/test routes and source authorization remain responsible for execution; a profile name does not prove that a build or test environment is available.

Adapters can later enrich the same inventory with concrete targets from CMake File API/CTest, Cargo metadata and .NET project metadata. Any adapter requiring process execution must use the existing execution policy and sandbox. Root-only scanning intentionally does not claim nested workspace coverage. No new command execution authority, workflow engine or configuration database is introduced.

The adapter contract test creates a mixed CMake/Cargo/.NET fixture, checks the common inventory, deterministic ordering, source-scoped profile preservation and unavailable-source behavior.

Validation: the CPU/Cozo adapter and catalog targets built with ccache; `test-tool-adapters` and `test-tool-catalog` passed without skips. This delivery does not install or restart the MCP service and does not claim model-backed behavior or automatic execution-route generation.


## Isolated Luna evaluation

A real `gpt-6-luna` run used an isolated project source containing `CMakeLists.txt`, `Cargo.toml` and `Fixture.csproj`. The test profile explicitly exposed `development.discover`; the prompt requested discovery and limitations without builds or tests. Luna called the tool, then read all three manifests. Its final draft identified CMake, Cargo and .NET metadata, stated that no execution profiles were listed, and correctly described the root-only, 256-entry and no-symlink limits. It did not claim concrete targets or test coverage.

The daemon trace recorded the response accepted after reflection and the runtime turn completed. The test client's 30-second HTTP timeout expired before it received the response, so end-to-end response delivery to that client was not verified. The timeout was in the test client; no daemon timeout is established by this observation.

The run contained 13 generation calls: one route selection, four planner calls, four reasoning calls, three reflections and one draft. Reported usage was 55,372 prompt tokens and 2,666 completion tokens; prompt tokens include cached tokens and are not a billing estimate. The first proposed plan was regenerated, and reflection requested manifest reads before confirming the build-system declarations. A single run does not establish typical latency, efficiency or general behavior. The result supports metadata orientation, not automatic discovery or execution of build targets and tests.

The private generation trace is retained at `/tmp/agent-interaction-followup-luna-bvvvl1k3/daemon.log` while available; it is not part of the repository and may be removed by temporary-file cleanup. The test environment was stopped after the run. No project build, test execution or production restart was performed in this evaluation.

## Lifecycle proposals

The inventory also includes one sorted `lifecycle_candidates` entry per detected build system. A candidate describes the configure/build/test operation, configurations and prerequisites with status `requires_host_profile`. It does not confer execution authority. See [project establishment](development-lifecycle.md) for the approved-profile driver and method.

## Nested units and reviewed specifications

The current inventory scans up to 2048 entries and five directory levels, excluding symlinks and common generated directories. It returns one lifecycle candidate per unit manifest, with a source-relative `unit` path. This supersedes the earlier root-only limit; traversal remains bounded and is not workspace graph resolution. Existing sources can propose a typed project lifecycle profile through `development.profile.propose`, using a compatible host adapter from `project.sources.list`. Pending profiles grant no execution route. See development-lifecycle.md for approval, persistence, stale-manifest rejection and execution-snapshot binding.
