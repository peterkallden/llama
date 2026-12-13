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
`result_complete` distinguishes full inline content from a smaller view. Execution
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
synthesis. This does not claim a new model-summary quality evaluation or a
passing full interactive debug graph.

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
