# Development evidence: tighter views and explicit plan ownership

## Status

Implemented in this sweep: Codex profile exposure for `context.resolve`, a mandatory-metadata budget guard, a focused native regression and an isolated MCP/Cozo context smoke. The follow-up implementation adds impact options and a tighter shared DSL projection, clangd function-scoped contract categories, and a version-aware bound-plan read projection. See code-analysis.md, context-graph.md and the validation report for the implemented contracts.

## Findings before the follow-up implementation

- `change-impact.h` requests contextual references and searches `tests/` with two context lines unconditionally. `change-impact-presentation.h` copies the complete test-candidate object into the compact view. In the observed request, test data occupied about 8500 of 13600 inline DSL characters. The shared flat renderer itself is already reused.
- `code.contracts` shares the small evidence collector. It reads a window from three lines before the target through twelve lines after it, then recognizes text containing `assert` or `requires`. The function signature may be the only returned candidate even when validation exists later in the function.
- `plan.get` requires an already bound plan ID and store. Adding it to a profile cannot supply that binding. The tool currently returns plan identity/version, goal, active step, next action, step summaries and optional history count.

## Proposed impact options

Use the existing collector, presentation layer and shared DSL renderer. Do not introduce a second compactor.

| Option | Proposed behavior |
| --- | --- |
| `include_excerpts` | Default off for compact output. Return path/line/symbol, evidence ID and basis; explicit opt-in adds bounded excerpts. |
| `include_tests` | Keep test discovery enabled for normal impact analysis, but allow false to avoid the dedicated search and candidate section. Omission must say `not_requested`, not imply no tests exist. |
| Existing `output_format` | Retain JSON compatibility and the existing full-evidence resources. Compact views can be tighter without silently changing the established JSON contract. |

Specify omitted-option behavior explicitly before implementation. Preserve legacy JSON defaults; use a versioned contract if changing acquisition defaults would break consumers. `include_tests=false` controls dedicated test discovery, not whether genuine test callers disappear from the semantic call graph.

Additional presentation improvements:

- Deduplicate candidate locations by path/line while merging text-match and semantic-reference evidence.
- Keep test metadata by default; place source excerpts in the retained evidence resource and fetch them on demand.
- Represent shared coverage/index warnings once, referring to them from sections rather than repeating the same objects.
- Keep counts, truncation, unavailable/failed sections and continuation references visible.
- Keep library calls collapsed in compact output as today; the full view already provides details.
- Reuse adequate evidence retained by the existing task plan only after checking its source state. Do not add a global analysis cache keyed only by HEAD.

Tests must verify disabled test discovery makes no test-search call, excerpt-free output contains no snippets, duplicate evidence remains traceable, raw-resource reads still work, and incomplete coverage is not promoted to completeness.

## Proposed contract improvements

Start with a bounded function/declaration extent from clangd's existing document-symbol information rather than a fixed sixteen-line window. Keep overload selection tied to the explicit source position. If the range is unavailable or too large, return a stated partial result and continuation/source references.

Separate three evidence categories:

1. Language/declaration observations: signature, qualifiers and explicit constraints when actually supplied by the semantic provider.
2. Source assertions and validation candidates within the selected function extent. Text matching must remain labeled lexical evidence; comments, strings and macro expansion cannot be presented as verified semantic conditions.
3. Optional related test assertions and API documentation, each with a concrete source location and evidence reference. Test candidates are not proof that all paths preserve an invariant.

Use the existing read adapters and budget controls. Keep the fuller impact traversal optional; a contract request should not automatically run every caller, callee and graph lookup. Do not introduce a new C++ parser or infer behavioral invariants from names. Stronger AST extraction can be a later provider capability, separately tested.

## Plan and context ownership

The plan is an independent canonical execution object: step identity/dependencies, execution status, version, observations, recovery state and evidence references belong to the existing plan runtime/store. Context is a read projection of that state alongside other authorized sources. A read must never start execution, revise the plan or create an empty surrogate plan.

For llama-agent execution, use the host's bound plan ID. For external Codex work, do not assume its private plan is present in our store and do not select the newest project plan heuristically. An explicit authorized task/plan binding would be needed for cross-client inspection.

The implemented bounded plan view reuses canonical plan state alongside the existing `common_plan_render_context` and observation projections, exposing identity/version, goal, active step, pending work, blockers and evidence references within budget. Preserve links to canonical details instead of copying mutable plan state into graph notes or memory. A separate plan-list/read API, if needed later, must be scope-bound and justified by an actual consumer.

Original implementation order after the context correction: tighten impact presentation and its options, improve function-scoped contract evidence, then extend a bound plan's read projection only where existing callers need more information.
