# Tool result retention and model projection

The host retains evidence separately from the model context budget. Accepted
results up to 64 KiB remain intact in plan observations. Larger plan observations
can be projected, while the native provider retains original tool output above
4096 bytes as an immutable resource, within the tool's existing accepted result
limit. This includes structured failure output within that limit. Oversized
rejected output remains subject to the existing host limit.

The resource uses the current project scope, or session scope when no project is
bound. It records the tool as provenance. The tool envelope carries
`full_result_ref` and `full_result_bytes`; the resource reference also travels in
the result's resource_refs. Projection prioritizes these fields. A storage error
is disclosed as `full_result_retention: failed`. A resource store must be
configured for this retention path. `resource.read` is excluded from duplicate
retention: its source resource and exact requested range already identify the
original bytes.

## Completion evidence

A workflow's completed-action brief no longer drops an executed operation merely
because its result is projected or large. Each brief includes the tool,
observation ID, execution status and a bounded result projection.
`result_complete` reports whether the retained result was truncated;
`projection_complete` reports whether the compact view contains all retained fields. Execution
success does not establish semantic correctness or task completion.

## Existing model compaction path

Full-result references use the existing resource store and authority checks.
`resource.inspect` and paged `resource.read` can recover exact content. When a
resource is selected for task-oriented processing, the existing
`resource_plan_chunks` and `resource_extract_chunk` runtime callbacks build a
fingerprinted chunk plan and call `common_agent_extract_resource_chunk` with
source ranges and the turn's scope. This is the existing resource-extraction
path, not a second summary store. A generated extraction is a model
interpretation of its covered source ranges; it does not replace the original
resource or establish coverage of unprocessed ranges.

There is no automatic model call after every large tool response. Conversation
compaction remains responsible for conversation history. Task-oriented resource
extraction is used when the selected task needs the referenced content. Automatic
selection of a summary solely from result size is not introduced here.

## Validation

The native provider smoke emits a result larger than 4096 bytes, reads its full
resource back and verifies the 5000-character field exactly. Reading that same
resource from a different namespace must fail. Focused context, tool-round and
workflow-recovery CTests pass. The isolated Luna bounded-child composition smoke
also passed through diagnosis, debug status, termination, host return and final
synthesis. This does not claim a new model-summary quality evaluation.

### Completion and projection completeness

Workflow continuation distinguishes `result_complete` (the retained tool result
was not truncated) from `projection_complete` (all retained fields fit in the
compact model projection). A shortened projection does not invalidate a
successfully acquired observation. Completed actions include canonical arguments
so reviews can distinguish repeated reads from new questions.

Debug completion review checks the called workflow's observation scope before
cleanup. A status-only request is satisfied by recorded status; the subsequent
terminate transition closes the session. Status remains a live read because
process state may change asynchronously within a stop generation.


### Luna completion-review regression

The isolated full-graph composition test passed after commit `c7d4a88edd`.
It used the mandatory diagnosis-to-debug call (`--require-child`), the regular
interactive debug graph, a generated CMake fixture, isolated Cozo stores and
Podman image `localhost/llama-agent-dev:execution-evidence`.

The observed sequence was diagnosis, development discovery, debug start, one
status read, `finish`, completion review selecting `complete`, termination,
host return to the saved caller and final diagnosis synthesis. The result
reported `ok: true` and `limit_reached: false`. No repeated status inspection
occurred. This validates the status-only call/return scenario; breakpoint,
variable-inspection and stepping tasks are not covered by this run.

Local evidence: `/tmp/workflow-luna-review-fix/luna-result.json`; daemon trace:
`/tmp/agent-debug-web-44uosmo4/daemon.log`. Temporary artifacts are not durable
repository fixtures. Reproduce using `scripts/agent-workflow-call-luna-smoke.py`
with `--require-child`, the built daemon/web binaries and the image above.
The rebuilt workflow-recovery and resource-retention CTests also passed (2/2).

## Applying the contract to other workflows

Completed-action projections are generated in the shared runtime continuation
callback and already apply to other workflows using that path. They include
canonical arguments and distinguish execution status, retained-result completeness
and projection completeness. Workflows need no separate result store or local
copy of this mechanism.

Review instructions must assess only the current workflow call's assigned work.
Parent synthesis and subsequent cleanup must not become missing evidence for an
observation phase. When asking for another read, identify a concrete unanswered
question rather than treating omitted projection fields as uncompleted work.
Keep semantic task completion separate from successful tool execution.

Apply these rules to each workflow's review and retry transitions where needed;
do not automatically mark every successful operation as satisfying the task.
Reuse versioned reads only through the existing opt-in read-reuse contract when
the identity and generation guarantee validity. Live status may change without
a generation increment and must remain refreshable. Workflows with external
side effects also need explicit cleanup/recovery paths after failure; the
status-only regression does not establish those paths for other workflows.
