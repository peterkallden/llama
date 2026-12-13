# Workflow call and return validation

The host retains the caller route and a bounded stack of return frames. Returned
child intervals are excluded from caller graph state, observation lookup and
result-contract verification. Evidence remains in the same plan. A returning
link may declare `return_state`; omitted values preserve the terminal caller.
This is graph composition. Direct invocation from an arbitrary free-method phase
is not implemented by this change.

## Model-free checks

The focused CTests cover plan policy, Cozo restart persistence, package loading,
workflow recovery, overlapping transition names, source identity projection and
route availability. The explicit return state is tested in the plan store and
retained in the durable route-entry fixture. SQLite codecs were updated but the
SQLite backend is disabled in this build; no SQLite execution is claimed.

## Luna composition check

The checked-in result uses a test-only bounded child with the real diagnosis and
sandbox debug tools. Five tool calls completed: failure summary, discovery,
debug start, status and terminate. The trace records return to the saved caller
and subsequent plan completion. `ok=true`, `limit_reached=false`, 166 reported
decoded tokens. No source was repaired. This proves composition through the real
host, model and sandbox path; it does not prove interactive debugging quality.

Run with the existing local key environment and local Podman debug image:

```sh
python3 -B scripts/agent-workflow-call-luna-smoke.py --bounded-child \
  --daemon build-agent-cpu-luna/bin/llama-agent-daemon \
  --web build-agent-cpu-luna/bin/llama-agent-web \
  --image localhost/llama-agent-dev:execution-evidence \
  --output /tmp/workflow-call-luna
```

The fixture creates a temporary repository containing only an intentionally
failing CMake addition example and uses fresh Cozo stores. It never registers
an existing user repository. The test shuts down its own services.

## Full debug graph remains unverified

Runs without `--bounded-child` reached the production debug graph. They exposed
and led to fixes for a missing bound debug blueprint, dropped project_source
metadata and an irrelevant analysis_profile selector on debug operations.
After those fixes, Luna still repeated observations or rejected completion until
the 16-step plan capacity was exhausted. A reasoning-effort experiment also
truncated a small structured-choice response. No passing full interactive debug
run is claimed, and no production budget or daemon configuration was changed.
Use `--inspect-locals` for the larger breakpoint/stack/variables task. The next
behavior investigation should examine completion decisions and their evidence,
rather than infer full debugging success from the bounded composition check.

A later host change adds an explicit child-completion scope to runtime requests:
return, caller synthesis and subsequent repair cannot be prerequisites for child
completion. The recovery CTest passes after this change. A full-graph Luna run
then selected no optional debug call and failed final evidence review because
that graph has no declared evidence-review repair. This is a separate unresolved
route/recovery behavior; it is not counted as a passing composition run.

The `--require-child` fixture makes only the test diagnosis link mandatory while
retaining the full interactive debug graph. After the child-scope correction,
that run still repeated inspection and exhausted plan capacity before returning.
This confirms that optional-call selection is not the only remaining behavior
problem. The bounded-child result remains the only passing Luna composition
check in this sweep. Do not treat either fixture switch as production behavior.
