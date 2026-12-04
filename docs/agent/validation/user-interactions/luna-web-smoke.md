# Isolated Luna web acceptance - 2026-12-04

Status: in progress. This page records observed failures and their corrections;
it is not a full acceptance pass yet.

## Setup

The host uses the CPU/Cozo/ccache build and HTTP generation profile `luna`.
The model credential is referenced through `OPENAI_API_KEY` from the existing
`~/scripts/env.sh` environment, never copied into project configuration or logs.
The isolated configuration is derived from `~/scripts/llama-agent-web-config.json`
and uses new localhost ports and separate Cozo memory, plan, data and resource
stores. Only a disposable Git source containing `settings.txt` is writable.
The initial content is `language=unset`.

The browser prompt asks the model to request Python/Rust through a form before
planning or editing, then prepare a minimal patch for host operation review.
The test identity has `workspace.patch: ask`; ordinary answers cannot approve it.

## Findings before the final rerun

1. Luna produced a real pre-plan language question. The file stayed unchanged.
   The development proxy rewrote Host to the adapter port while the browser sent
   its front-door Origin. The host correctly rejected this mismatch. The Vite
   proxy now preserves Host (`changeOrigin: false`), retaining the host's normal
   first-party JSON checks instead of weakening them or special-casing a port.
2. With the proxy origin explicitly configured, the form was shown and Python
   was accepted. Resume failed at `resolve_agent_runtime_input_plan`: the resident
   gate demanded an existing active plan even for `route_selection`, whose
   checkpoint deliberately has no plan. The file still stayed unchanged.
   The gate now admits only an answered native route question with no plan cursor,
   then lets the normal driver perform route admission with the saved ceilings.
   Missing/changed/terminal saved-plan checks remain intact.

`test-agent-research-driver` now covers the resident seam directly: unanswered
input, another turn, an injected plan cursor, an unrelated question, valid
plan-free route continuation, and ordinary missing/changed/terminal plans.
The earlier scripted-driver fixture had not exercised this resident admission
boundary, which explains why model-free pre-plan tests passed before the live run.

The first failed live task was explicitly cancelled before restarting only the
isolated environment. Cozo retained the project and chat catalogues, and the
fixture remained unchanged. No production service was restarted or installed.

3. The next live run accepted Python and passed resident admission, but control
   reads timed out behind the single execution worker. A deterministic test
   blocks an ordinary tool, queues another ordinary tool and issues native
   interaction control concurrently. It failed before the correction and passes
   afterward. Only `_host.interactions` takes the synchronous control path through
   the existing service and authenticated executor; ordinary tools remain queued.
   Dispatcher locks are not held during control execution or resumption.
   Six targeted CTests passed (see `control-lane-ctest.txt`).
4. Generation traces show the initial family selection choosing `repository`.
   Both the initial planner and later method continuations then see only
   `repository.read` and `repository.snapshot`. The same retained planner never
   sees `workspace.patch`. This is a catalog-lifetime mismatch, separate from
   review authority. The phased-method correction preserves the existing
   authorized catalog for concrete slice selection; dispatch policy still gates
   writes. Live approval/write acceptance remains pending.

## Corrected-catalog rerun

All 22 selected CTests passed (`corrected-chain-ctest.txt`). Luna again asked for
Python/Rust and accepted Python in the same assignment. The new planner sees
multiple authorized families rather than only `repository`, confirming the
catalog-lifetime correction. It still cannot see `workspace.patch`: the host's
container-availability filter removes its `sandbox_execution` risk class. The
patch adapter itself performs a reviewed native file mutation, not sandbox
execution. Its classification is being corrected to `artifact_write`, retaining
write policy and confirmation; container-backed build/test remain hidden without
a backend.

This rerun then ended with an explicit argument-binding failure before writing:
a host-renamed source step ID was 91 bytes, while the binding resolver applied
the 64-byte model-alias limit to that durable identity. The attempted source-list
binding also chose a container field rather than a scalar source ID; correcting
the host identity check must not imply that invalid typed model output is valid.
The fixture remains `language=unset`; no reviewed write is claimed.

## Model-facing review contract follow-up

With patch availability corrected, the live planner can see `workspace.patch`
and reads the authorized `settings.txt`. It repeatedly prepares the change as
reasoning instead of invoking the review adapter. It eventually attempts a
patch with invalid operations, and no bytes are written. Two missing contract
projections were identified: the effective `ask` policy did not explain that a
concrete tool call requests review before publication, and the operations item
schema exposed an arbitrary object rather than the adapter's required `type`
and its accepted line/content fields.

The native model projection now describes the effective review gate, and the
catalog schema describes all five existing operation types and one-based
inclusive line ranges. These clarify existing behavior; they do not supply user
consent or bypass policy. The host-tool-selection regression checks both the
review description and operation schema. A final live acceptance pass is still
required; the earlier read/prepare attempt is not reported as an approved write.

## Trusted review reached; resume catalog mismatch

The final-contract live run reached a real native policy review with exact
`settings.txt` before/after content. The file was independently checked as
`language=unset` while waiting. The browser approval was sent through the trusted
review adapter. Resume then failed closed with `route binding is stale:
execution envelope or policy revision changed`; the file remained unchanged.

Inspection found that `plan.get` was registered only when the bound plan ID
was nonempty. The initially admitted route therefore omitted it, while the
post-approval route included it. The envelope hashes the authorized tool names,
so this data-dependent registration changes its identity without a policy
change. Registration is now stable when the plan store and host plan-ID binding
exist. Calls before the first plan return `tool.plan_get.unavailable`. The
adapter regression exercises the same registry before and after the first plan
and compares its registrations with a freshly bound registry. The envelope
fingerprint check remains unchanged. Live confirmation of this last correction
is pending.
