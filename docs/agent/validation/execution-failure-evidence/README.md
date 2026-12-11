# Failure comparison and receipt-bound crash evidence validation

Date: 2026-12-11. Existing CPU/Cozo/ccache build, eight build threads. No model
inference, production restart or tool installation is part of this increment.

## Contracts

- Stable failure signatures preserve source files and assertion values while
  ignoring moved source positions. Large/third output logs remain analyzable;
  actual read ranges and incomplete coverage are explicit.
- Sandbox artifact handles become immutable byte resources before receipt
  sealing. Binary NUL bytes/hashes are preserved; traversal is rejected.
- Receipt-bound crash analysis reads only resources authorized for the current
  caller and listed in that receipt. The tests cover exact bytes, temporary
  cleanup, cross-project denial, hash tampering and separation from legacy paths.
- Native receipt analysis does not require the current repository to exist.
  Legacy filesystem analysis still requires source selection. Neither path
  changes operation reviews or resource authorization.

## Functional fixtures

The existing CMake, Cargo and .NET lifecycle smokes exercise configure/build/test,
compilation and test failures, immutable input snapshots and nested units. They
also run the new bounded execution-evidence collector.

The native evidence smoke compiles a disposable C fixture and lets GDB generate
its core. It verifies capture/hash identity and rejects a missing mapped binary
or a fake core. GDB-generated fixture cores intentionally avoid dependence on
host `core_pattern`; this is not evidence that the kernel writes cores inside
all sandboxes. This host routes kernel dumps to Apport; no kernel settings were
changed.

An isolated image `localhost/llama-agent-dev:execution-evidence` extends the
existing cached debug SDK with the updated lifecycle scripts, using no network.
It does not replace the production image. The authenticated web/daemon smoke
checks retained full logs, source-bound diagnosis/debugging, repair, fresh-source
verification and continued readability of the original failure log.

Repeat the core checks with:

```sh
ctest --test-dir build-agent-cpu-luna \
  -R '^(test-tool-adapters|test-tool-catalog|test-agent-native-crash|test-agent-project-sources|test-agent-development-evidence|test-agent-development-lifecycle-.*)$' \
  --output-on-failure
python3 -B scripts/agent-development-evidence-smoke.py --output /tmp/native-evidence-check
python3 -B scripts/agent-debug-web-smoke.py \
  --daemon build-agent-cpu-luna/bin/llama-agent-daemon \
  --web build-agent-cpu-luna/bin/llama-agent-web \
  --image localhost/llama-agent-dev:execution-evidence \
  --output /tmp/execution-evidence-web
```

The legacy environment-gated native smoke also exercises receipt-bound analysis
when its root contains a retained `.crash.json` bundle. Point it at the captured
artifact directory, with `LLAMA_AGENT_NATIVE_CRASH_SMOKE_EXECUTABLE` and
`LLAMA_AGENT_NATIVE_CRASH_SMOKE_DUMP` set to the relative names from the bundle. Set
`LLAMA_AGENT_NATIVE_CRASH_REQUIRE_RECEIPT=1` to fail rather than silently testing
only the legacy path if receipt support or a bundle is missing.

The GDB receipt-bridge smoke uses a test-owned receipt envelope and source-identity
fixture around real executable/core bytes. The authenticated web/daemon run
separately verifies receipts and snapshots produced by the actual sandbox path.
A complete kernel-originated container core is not claimed on this Apport host.

## Final results

**13/13 focused CTests passed, no skips**; see [ctest.txt](ctest.txt). These include
real CMake/Cargo/.NET executions, real GDB capture and receipt-bound analysis,
real Podman success/failure artifact collection and the DAP fixture. The
Kubernetes check validates configuration contracts only; no live Kubernetes or
LXC cluster was tested. The LXC target was compiled.

[The capture report](capture.json) records original executable/core hashes.
[The GDB result](native-crash.json) reports SIGSEGV, a real `main` frame and source
location, with receipt provenance. This is diagnostic evidence, not a generic
root-cause inference. [The isolated web result](web-result.json) separately
confirms the production receipt/log/source/repair path.

The integration exposed three relevant latent issues: Docker collected artifacts
only on successful runs; real GDB wrapped CLI-executed MI records in quoted stream
messages, producing empty frame fields; and debug receipt flattening held a
reference into an ordered JSON object while inserting root fields. Those seams
were corrected. The latter was reproduced under GDB in the isolated daemon and
verified by the successful web/DAP rerun. Kubernetes/LXC failure-return artifact
paths were aligned; LXC artifact mount permissions now match workspace-write
semantics used by the other backends.

Test setup corrections were also required: CMake defines production tool targets
after the test directory, so resource-backed native tests must key off the runtime
option rather than early target existence. The native smoke can now require that
branch explicitly. The catalog fixture was updated for the two input forms and
now validates receipt, legacy-path, mixed and empty calls against the real schema.

No model evaluation, managed dump analysis, production image replacement or
production daemon restart was performed. No isolated validation containers
remained after the completed smokes.
