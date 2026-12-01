# Code analysis status and shared compact result verification

Verified on 2026-12-01 with the CPU/Cozo build and ccache. No model inference was
run and the active production daemon was not restarted.

## Implementation

- Code tools share observed index status without certifying project-wide coverage.
- The existing flat DSL generator now renders result values using the same
  flattening, quoting and `x-agent-flat` directives as calls. Existing call behavior
  remains covered by the codec/catalog tests.
- Change-impact constructs a structured relationship view and retains full JSON
  evidence and full relationship DSL through the existing scoped resource store.
- Planner observations retain coverage and continuation references when budgeted;
  legacy shortened DSL strings are not rendered as partial relationship assertions.
- Git `linguist-vendored` attributes provide explicit presentation ownership.
  Missing metadata remains unknown. No function-name or vendor-path list is used.
- HTTP MCP registration uses canonical schemas when the native model projection
  is unchanged. This corrects resource URI reads without changing model aliases,
  profile visibility, provider-specific contracts or resource authority.

## Results

[Six CTests passed](ctest.txt): tool adapters, catalog, clangd protocol, plan
context, tool-output codec and MCP App bridge. Contracts include overlapping
index progress, idle-with-unknown-coverage, literal result values, metadata roles,
resource retention, context escaping, continuation and canonical MCP input.

[The isolated smoke passed 17 checks](smoke-result.json), including real clangd,
web approval, HTTP/stdio MCP, Cozo restart persistence, compact result generation,
full evidence and DSL reads through resource paging, and cross-project denial.
The denial is checked as an actual unavailable-resource failure, not merely an
input-schema or tool-policy rejection.

The fixture's full retained JSON was 19,400 bytes. Its compact result body was
5,865 bytes (about 70 percent smaller); the DSL string itself was 4,151 bytes.
These are result-body measurements for one generated fixture, not token counts,
whole-protocol costs or evidence of improved model reasoning.

The initial smoke profile did not expose change-impact. The isolated test host
now declares its exact tool inventory and uses separate analysis/code-analysis
clients; production profiles were not broadened. Resource rereading then exposed
the HTTP model-id/canonical-URI mismatch, which was corrected and regression-tested.
An optional inspection through the preexisting live MCP connection did not return
within its allotted interval and was cancelled; it is not counted as passed.

Reproduce using the CTest targets above and:

```sh
python3 scripts/agent-project-sources-smoke.py build-agent-cpu-luna --output /tmp/code-analysis-compact-smoke
```

The smoke uses temporary repositories, dummy tokens and loopback ports. Detailed
local build and run logs are in `/tmp/code-analysis-compact-*`; committed summaries
are the durable record. Production deployment and model-backed evaluation remain
separate from these checks.
