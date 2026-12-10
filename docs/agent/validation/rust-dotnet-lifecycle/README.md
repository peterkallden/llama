# Rust and .NET sandbox lifecycle validation

Date: 2026-12-10. CPU/Cozo daemon, Luna HTTP inference, Podman execution.
No production service restart or push is part of this validation.

## SDK and isolation checks

Image: `localhost/llama-agent-dev:lifecycle-rust-dotnet`.
Verified installed SDKs: rustc 1.75.0, Cargo 1.75.0, .NET SDK 8.0.134.
The SDK-generated MSTest template cached Microsoft.NET.Test.Sdk 17.6.0,
MSTest.TestAdapter/MSTest.TestFramework 3.0.4 and coverlet.collector 6.0.0.
These are the tested local versions, not a claim about latest SDK releases.

`cargo-passing.json` and `dotnet-passing.json` each record all three lifecycle
stages passing with two actual automated tests. The corresponding `*-failing`
reports deliberately replace addition with subtraction: configuration/build
succeed and the real test runners fail. All four expected outcomes passed.
Use `scripts/agent-sandbox-sdk-smoke.py` to repeat these checks.

Execution has no network, a read-only root/source, noexec temporary storage,
two CPUs, 2 GiB memory and a 256-process limit. Package downloads occur only
when constructing the operator's image. No host SDK installation was needed.

.NET first failed with NuGet-Migrations in the read-only container. A strace
showed native mutex creation under the passwd home `/root/.dotnet`, despite
HOME/DOTNET_CLI_HOME overrides. Setting the image's passwd home to writable
`/tmp/lifecycle-home` fixed real MSTest execution without relaxing isolation.

## Product contract checks

The daemon and affected CTests were built using ccache and eight build threads.
Six checks passed in the restricted environment; the daemon MCP configuration
check could not protect its source index cache there. That same test passed
with permitted cache access (`ctest-mcp-elevated.txt`). Combined: seven checks
passed, none skipped. The initial result is retained in `ctest-initial.txt`.

The Luna run exposed two integration defects, corrected in d52db4a965:

- A reviewed create-file group could not publish `src/lib.rs` when `src` did
  not exist. Publication now creates missing parents after validation/review;
  the existing conditional file rollback remains in place.
- Bounded tool observations discarded build receipt/stdout references after
  earlier metadata fields filled the field budget. The shared compactor now
  prioritizes those references. It does not enlarge model context budgets.

Regression tests cover nested project creation and output handles under both
normal and severe observation projection limits.

## Luna integration

Requests go through the first-party web adapter into the daemon, using fresh
project scopes and Cozo stores. Fixtures initially contain only a README and
Git initialization, with no manifest or implementation. Luna selects the
adapter, proposes files, receives host review, snapshots the resulting source,
executes the lifecycle and reads retained output. The test operator approves
only inspected concrete changes. No credential/configuration files are stored
with these artifacts. This is a web-API integration check, not a browser UI
interaction test.

### Rust

Completed successfully. Luna created Cargo.toml and src/lib.rs as a reviewed
group, captured the complete three-file snapshot, ran configure/build/test,
and reported two passing unit tests (zero doc-tests). The retained stdout
SHA-256 was independently checked against the execution receipt.
See `rust-luna-summary.json`, `rust-luna-receipt.json` and
`rust-luna-stdout.json`.

### C# initial attempt

Not accepted as a completed task. Luna initially created only the project
manifest, then attempted invalid local plan aliases during repair. The host
rejected those references. A manifest-only lifecycle exited zero but discovered
no tests; this is not evidence that the requested implementation/tests passed.
The phase review correctly kept implementation and verification outstanding.
`dotnet-initial-summary.json` retains the failed task status.

The continuation created the implementation and two real MSTest cases through
a reviewed group, then successfully ran all stages with two discovered passing
tests. Its final review still rejected completion: compact observations had lost
the snapshot linkage, and the driver report did not explicitly identify its
source-relative manifest. `dotnet-continuation-summary.json` preserves that
failed final-review outcome. The raw execution receipt was source-bound.

The follow-up correction preserves `source_snapshot` in the shared bounded
projection and reports the driver's validated source-relative `unit`. Nested
CMake/Cargo/.NET functional CTests and the offline SDK smoke verify this added
identity. This corrects the evidence seam instead of relaxing final review.
The final verification is recorded separately below. These continuations must
not be presented as unattended first-attempt success.


### C# final verification

Completed successfully after the evidence correction. Luna inspected the
manifest, implementation and both MSTest methods, captured a fresh four-file
snapshot, ran Debug configure/build/test, read its issued receipt/stdout and
reported two passing tests, zero failures and zero skips. It explicitly checked
snapshot URI/hash linkage and `unit: IntegerAdd.csproj`. The test operator also
checked the retained stdout SHA-256 against the execution receipt.
See `dotnet-luna-summary.json`, `dotnet-luna-receipt.json` and
`dotnet-luna-stdout.json`.

The final seven contract checks all pass in one permitted-access invocation
(`ctest-final.txt`). The three lifecycle functional CTests also pass with no
skips (`ctest-lifecycle.txt`). The four offline image outcomes pass with the
updated report identity. These results establish the tested small projects,
not general large-workspace, arbitrary dependency or every test-framework support.

Local web configuration now selects the SDK image for developer-build and
exposes the shared CMake/Cargo/.NET adapters. The local launcher README explains
image construction and cached package references. Credentials remain in the
existing external environment file; none are copied into project Git. Only
the disposable test daemon/adapter were restarted during this validation.

Local correction commits: d52db4a965 (directory publication/output references)
and 5b98667e2b (source identity/manifest reporting). The final image ID is
`fa690598059695554c8c8d50f90199cb6c47eb5e32a3291c6850ed4aab0bcdf2`.
