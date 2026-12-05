# Development discovery

`development.discover` is a read-only orientation tool bound to the selected authorized project source. It returns `development-inventory.v1`: metadata candidates, source-scoped execution-profile metadata, completeness and truncation flags, and explicit limitations.

The first version examines at most 256 entries in the source root, excludes symlinks, and recognizes CMakeLists/CMake presets, Cargo.toml, and .NET solution/project files. Paths are relative to the selected source. Entries are sorted. No configuration, language server, build tool, package restore or test process starts.

This is an inventory seam, not a target parser. Metadata candidates do not prove which generated targets or tests exist. The model can inspect them through existing repository tools and use development.test_select for evidence-backed candidates. Existing development.build/test routes and source authorization remain responsible for execution; a profile name does not prove that a build or test environment is available.

Adapters can later enrich the same inventory with concrete targets from CMake File API/CTest, Cargo metadata and .NET project metadata. Any adapter requiring process execution must use the existing execution policy and sandbox. Root-only scanning intentionally does not claim nested workspace coverage. No new command execution authority, workflow engine or configuration database is introduced.

The adapter contract test creates a mixed CMake/Cargo/.NET fixture, checks the common inventory, deterministic ordering, source-scoped profile preservation and unavailable-source behavior.

Validation: the CPU/Cozo adapter and catalog targets built with ccache; `test-tool-adapters` and `test-tool-catalog` passed without skips. This delivery does not install or restart the MCP service and does not claim model-backed behavior or automatic execution-route generation.
