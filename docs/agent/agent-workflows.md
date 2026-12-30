# Agent workflows

## Uploaded-resource orientation

An uploaded file without an accompanying question receives a separate,
read-only initial orientation turn. This reuses the preferred document-analysis
blueprint and its host-owned resource resolution and chunking; it does not add
a separate orchestration graph. The orientation describes the resource and
extraction limits, then asks for the user's next goal. It does not edit the
document, search externally, or automatically continue into dataset analysis.
After the user states the goal, ordinary route selection can choose a dataset,
research, editing, or other applicable workflow. An explicit question sent
with an attachment skips the duplicate orientation, keeps the exact question,
and requires the answer to use the attached resource through the normal tools.
The host requires a successful content read of a bound resource; this question
path may use bounded relevant reads. The initial orientation path is stricter:
it requires complete validated coverage, including all host-generated text
chunks, before the initial summary can be accepted.

Coverage is tracked independently for each required source and tied to the
turn's task fingerprint, source-content fingerprint, representation and
parent-linked resource. A partial read of one attachment cannot satisfy a
second attachment. Unresolved chunks, missing or duplicate chunk indexes,
gapped byte ranges and processor failures remain explicit coverage gaps. A
later question can reuse findings from a complete orientation only when the
same authorized source fingerprint is still current; task-specific reads can
still be requested as needed.

This page describes runtime workflows (not GitHub Actions workflows).

## Workflow composition and debugging

Workflows can connect through declared `continuation_links`. At a declared terminal state the runtime offers eligible target workflows, validates revisions and scope, and binds arguments from retained structured observations. Continuation use limits and ordinary execution policy still apply. This existing capability is different from an arbitrary nested workflow call/return stack.

Starter v62 includes `workflow://development/failure-diagnosis`, which can optionally continue to `workflow://development/debug` with the summarized execution receipt. The dedicated `development-debug-v1` blueprint binds the latter graph. Shared development diagnosis procedures make these paths discoverable without forcing debugging on unrelated development tasks. See [debugging and the repair loop](development-debug.md#debug-family-blueprint-and-workflow-continuation).

## Development methods and knowledge gaps

The JSON starter package supplies the current development methods for repository
investigation, feature implementation, regression repair, compile diagnosis and
runtime diagnosis. The older development blueprints and one-action repository
inspection/change/regression workflows have been removed from the current
package. The built-in fallback no longer installs development methods; load the
JSON starter package to make them available. Its small dataset/OpenAPI fallback
and shared safety procedures remain available.

Development methods share local-first source investigation, diagnosis, execution
authority and verification procedures. They can report a diagnosis without
modifying code, and a denied, unavailable or unrequested build is not successful
verification. Templates do not independently authorize workspace changes,
commands or web access.

The model assesses whether an external question matters and chooses from the
host's available sources. The shared procedure recommends checking applicable
local evidence first and primary external sources when needed; a library name
does not trigger a provider or a web search. Findings carry source and version
context through existing plan observations and resource references. Graph
lookup and policy-gated proposals remain optional.

Research uses the existing escalation and evidence bridge described below;
there is no separate callable framework-research workflow or subworkflow stack.
Model-backed route choice and execution need separate verification in a host
with the corresponding tools and permissions.

### Current development methods (starter v51)

Version 51 keeps test discovery and relevance model-owned through existing repository/code analysis and research escalation. `development.test_select` preserves proposed tests with source locations and evidence references even without registered execution routes. Host mappings are optional suggestions; host authorization remains a separate execution check.

Version 50 integrates optional `code.change_impact` briefs into the existing shared analysis instructions. Repository change methods consider a brief after locating the target and before design; regression repair considers it after localizing the failure. Entry-point investigation inherits the shared evidence and handoff guidance. The model chooses whether the tool adds useful evidence, and the ordinary phase review records sufficiency or remaining gaps. No new phase, execution authority or mandatory tool call is introduced.

Brief observations, hashes and coverage gaps travel through existing plan evidence. Test matches and graph notes remain candidates for model interpretation. Successful collection does not verify a change or establish complete impact; changed source requires rechecking affected evidence. Existing authorized comprehension-refresh methods may propose durable notes after verification. The brief itself performs no writes. The tool is available in the `developer-read` and `code-analysis` profiles; explicitly configured tool lists must expose it to make it selectable. Import the updated starter through the existing bootstrap path; repository changes alone do not update an already running daemon's imported methods.

Version 49 adds `repository-change-v5`, `regression-repair-v5`,
`repository-investigation-v3`, `development-compile-diagnosis-v2` and
`development-runtime-diagnosis-v2`. Only these current development definitions
are supplied by this starter package. Shared code overview and entry-point
analysis methods remain separate. The generic `supersedes_blueprints` contract
is still available to other imported libraries; this package no longer needs
replacement lists for definitions it does not contain.

Saved task history and historical library import receipts are not deleted.
Library-bound resume still requires its authorized historical definition;
removing current starter entries does not bypass that identity check.

These methods deliberately retain the ordinary planner instead of binding to
the one-action version-1 development workflows. `phase_review_required` enables
a generic method contract over the retained `blueprint_outline`: the model
assesses exact phase IDs in dependency order, with `satisfied`, `not_needed`,
`remaining` or `blocked`, an explanation and existing evidence references.
The host validates identity, dependencies and provenance, then stores versioned
`method_phase_review` observations in the same task plan. SQLite and Cozo keep
both method metadata and progress. A phase decision is not a tool receipt or
proof that code changed; it does not alter learning, authority or verification.

After a bounded slice, remaining feasible work returns through the existing
reflection plan-repair function to the normal planner. It receives the current
phase decisions and observations, proposes a bounded slice, and the host
remaps identities and checks the ordinary route and plan policy before adding
work. A phase may need only reasoning. Failed mandatory calls remain failed;
a corrected call can replace its failed node with fresh arguments, retaining
old diagnostics. Identical blind replays and ambiguous replacements fail closed.
No phase decision silently handles a mandatory execution failure.

New work always receives fresh execution identities, even if it uses the same
tool as an earlier failed call. Replacement requires an explicit host-issued
`repair` handle (`repair=r1` in DSL, or `"repair":"r1"` on a JSON tool step).
Only failed steps are offered as targets. A replacement retains the target's
tool, mandatory/evidence requirements, provenance and dependencies. Omitting the handle
does not permit an identical replay of a failed call. The host maps the slice's
local identities and result bindings to execution identities before comparing
failed calls and checking the ordinary plan policy. No repair handles are persisted
or client-selected.

A method slice rejected by host validation is never published or executed.
The same planner may receive one additional attempt with the validation error,
retained observations and unchanged tool authority. Transport failures do not
trigger this retry. Planning occurs in the existing `frame` cognitive mode;
a descriptive `next_action` supplies guidance rather than standing in for new
executable work.

The model's review view uses short request-local evidence handles such as
`e1`. The host restores exact durable observation IDs before checklist and
phase validation or persistence. Unknown handles fail validation without fuzzy
matching. Only host-owned reference fields are projected; user requests, drafts
and source text are kept intact. The mapping never modifies the stored plan.
Reasoning steps use the configured generation budget rather than an implicit
128-token ceiling. They receive one bounded structural regeneration for an
invalid or truncated JSON result, retain local schema validation, and report
decoded tokens from both attempts. Context admission includes the configured
output reservation. Artifact-section generation keeps its existing contract.

Material knowledge gaps can use existing research escalation. Its completion
observation and resource references return to the same task, whose later phase
reviews can use that evidence. This is not a new callable research workflow or
an arbitrary subworkflow stack. The specialized compile/runtime methods share
diagnosis procedures with implementation work; no error-message dictionary
selects them. Regression repair explicitly retains its guard phase, and source
snapshot, hash, patch-receipt and post-change verification procedures remain in
force wherever those host tools are available and authorized.

Phase execution decisions consume existing runtime, tool and configured plan
revision budgets. They do not consume final-answer wording-repair rounds.
For unfinished work, reflection assesses all relevant phases and describes missing
evidence or execution in reasons and revision guidance. It may leave several
phases unresolved. The host derives a dependency-ready frontier; the existing
planner selects one issued `pN` handle and plans a bounded slice using its normal
authorized tool contracts. JSON planning uses `method_phase`; compact DSL adds
`phase pN` before the ordinary plan. The host resolves the handle and retains
its durable phase and turn identity separately from the model-facing step alias. It does not interpret request
keywords or choose an evidence provider. Legacy `next_work_kind` and
`next_work_goal` annotations are optional, may be empty or null in JSON, and do
not select execution.

A third consecutive equivalent operation in the same unresolved phase is
rejected when two completed read-only calls with a known turn ID used the same arguments and
their complete, persisted observations have the same JSON result. The planner gets one bounded correction with that specific error.
Changed arguments (including pagination), changed results, and a different
intervening operation are allowed. Two identical completed reasoning steps in the same turn also cannot justify
an identical reasoning-only continuation in that phase. The guard is skipped if the host has no turn ID, since the user may be explicitly
asking for a refresh. These checks bound repeated operations; they do not claim to recognize
all semantically equivalent searches or prove source freshness.
Final acceptance still requires the answer-review budget and a decision for
every method phase. Blocked phases require a blocked user outcome; disabled
review cannot bypass pending phases. This does not increase host execution
budgets or make unavailable modification/build/test operations available.

The model-free `llama-agent-development-method-smoke` exercises local inspection,
phase persistence, normal-planner continuation to an external source and final
review using deterministic host stubs. Run it after building via
`scripts/test-agent-development-method-smoke.sh` with `LLAMA_BUILD_DIR` pointing
to the intended build. It does not establish live Luna quality, network access,
actual code editing or compiler/test success; those need separate model-backed
and authorized verification.

### Development execution and recovery boundaries

The existing runtime uses a shared `continuation-context.v1` projection for
reflection and continuation planning. It exposes the remaining execution rounds,
tool calls, plan revisions and new-step slots, together with the latest host
failure for each unresolved operation. Failure data is untrusted context; it
does not authorize a tool, route transition or relaxation of a workflow check.
Technical recovery actions distinguish argument repair, source inspection,
explicitly retryable execution and blocked operations. An unchanged retry needs
an explicit host declaration and is bounded to one retry per failed execution
identity. Missing declarations on old saved review records retain their legacy
review interpretation; new unchanged method retries require explicit evidence.
Dispatched failures retain a fingerprint of the actual call, so a changed call
does not inherit an earlier call's retry count. Older failures without a
fingerprint are handled conservatively. Replacing or adding a step cannot give
an unchanged failed call a fresh identity to bypass the retry bound.

Both successful and failed dispatched calls consume tool budget. Before applying
reflection work, the host checks the proposed slice against the remaining
budget. With no execution round left it does not invoke a continuation planner
or reset failed steps. The active plan and its unresolved requirements remain
saved, and the turn reports a limit rather than an accepted answer. Existing
mandatory tool work is also retained if the tool budget runs out before dispatch.
host-authorized research escalation keeps its own policy; this helper does not
extend configured limits. Ordinary planning, phased methods and reflection of
declared workflows use the same admission check, with route and verification
checks still applied by their existing owners.

Repository text reads return whole-row pages within their response byte limit.
`requested_*` fields describe the requested interval, `returned_*` the actual
page. `range_has_more` describes unfinished data in that interval; `has_more` and
`next_start_line` describe remaining data in the file. `complete` applies to the
requested interval. An oversized single row produces a limit error instead of
an empty successful page or a non-advancing cursor. The hash and rows are derived
from the same byte snapshot; callers should check the hash across pages.

Route selection exposes each candidate's authorized operation families. A blueprint
can guide research only when the host also exposes the corresponding tools;
listed tools do not grant command execution or workspace modification authority.

Repository and workspace text search use a bounded worktree inventory (Git ignores
apply when available), with a bounded filesystem fallback excluding `.git`.
Search returns `complete`, `stop_reason`, scan counters and the enumeration method.
A hit limit, scan limit or skipped file does not establish exhaustive absence;
narrow the requested path or use the code-analysis tools for further inspection.
Line reads expose `total_lines`, `has_more` and `next_start_line` independently of
resource byte/chunk continuation. Resource handles must come from host-issued
resources; an unknown handle is a binding error, not a missing source-file URI.

Research source selection separates an exact user quote from the registered source
identity. The model interprets the quoted request against source descriptions;
the host checks quote provenance and authorized identity. No keyword aliases map
natural language to providers. An unavailable explicitly requested provider must
be disclosed rather than silently replaced with general web search.

Response review distinguishes the full user task (`satisfied`, `remaining`,
`blocked`) from completion of scheduled plan steps. Remaining feasible work needs
plan repair or authorized evidence gathering; merely rewording an incomplete
answer is not completion. A genuinely blocked result must disclose its limit.
An explicitly non-retryable host failure cannot be reset unchanged by reflection.
These checks preserve existing budgets and do not authorize additional tools.

## Hypothesis inquiry

The starter package includes `hypothesis-inquiry-v1` and
`workflow://research/hypothesis-inquiry@v1`. The host selects an available
source type for an initial search or inspection, then executes a separate
challenge transition using that same source type. Declared paths cover web
search, resources, datasets, OpenAlex and Eurostat when the corresponding
tools are available and authorized. The blueprint asks for alternative
explanations, source inspection and explicit limitations. Search hits and
metadata are discovery leads, not evidence of a source's conclusions.

The two transitions establish that both searches were attempted; they do not
prove that returned material supports or contradicts the hypothesis, or that
the model read and compared it correctly. A failed or unavailable transition
does not establish absence of contrary evidence. The graph does not yet choose
different source types for the two transitions or provide a complete
cross-source evidence assessment. In particular, the current research adapter
can label some successful reads as `supports` without a semantic assessment;
that limitation applies to this workflow too.

`scripts/test-agent-hypothesis-workflow-smoke.sh` exercises package import,
route eligibility and the support-to-challenge continuation with simulated
observations. It is model-free and does not verify real provider access or the
quality of a model's assessment.

## Contracts

- A **blueprint** describes a task goal, constraints, assumptions and success
  criteria. It may be useful without a bound executable workflow.
- A **workflow** describes a host-approved method and its execution authority.
  Definitions are stored as plan-store records and referenced by immutable
  workflow identity and revision.
- A **procedure** is reusable methodology or guidance; it does not itself grant
  tool access or define an executable path.
- A **workflow graph** is a bounded host-owned transition system. It may name
  only route-resolved tools, terminal states and dataflow from recorded host
  observations. It is not a new domain-specific planner.

For a read operation where an HTTP failure is an expected limitation, a tool
transition may declare `failure_terminal_state` and a bounded
`handled_http_statuses` list. The target must be a declared terminal state.
Only the host can record the outcome after the matching tool response; the
tool step remains failed, and the result is presented as a source limitation.
Other statuses, transport failures and policy denials retain their ordinary
repair or failure behavior. This does not itself select or authorize a new
research workflow.

Workflow definitions declare semantic `required_capabilities`, optional
`optional_capabilities`, and host-state `required_context`. Required
capabilities gate route eligibility. Optional capabilities are included only
when the host can resolve them in the active tool view; those resolved tools
are part of the route envelope and its fingerprint from route selection.
Context requirements are checked separately and do not grant tool authority.
Legacy `continuation_workflow_targets` remain supported for dataset handoffs.
When a linked target's entry does not declare `model_supplies_arguments`, the
host uses the same deterministic argument materializer as later graph steps.
The tool, static inputs and observed candidate identity are validated without
an extra argument-generation call. Missing or conflicting inputs fail closed;
the host does not ask the model to invent replacements.

A model-driven entry that requires an unbound record identifier can return
`selection.decline` with empty arguments. This is a selection result, never an
executable tool. Automatic routing can then exclude that route and ask the
model to select an available discovery workflow. An existing host-bound
identifier removes this decline option. The same contract applies to native
JSON and compact DSL.

New cross-workflow handoffs use `continuation_links`, which bind a source
transition and terminal state to a target workflow revision and may carry
JSON-pointer bindings from successful structured observations, including a
named completed transition. A model choice over host-returned candidates is
persisted as a host-validated structured observation after its following tool
action succeeds. Model prose cannot satisfy a binding or create a verified
resource/dataset reference. The host recompiles only declared targets against
current applicability and execution-envelope policy. A unique eligible route
is deterministic; multiple routes use the bounded route selector. A link may
set `optional: true` to offer finishing with the current evidence alongside
eligible continuations; the model chooses using the task and completed
observation. An optional link does not grant capabilities or override budgets.
A binding may set `candidate_id` to a JSON pointer within each item of the
array at `source`. The model selects an ID from that host-observed array, and
the host verifies membership before binding it to the target tool. This does
not make a candidate a verified fact. Existing links without these fields keep
their prior behavior. If a
required source value is missing, the host records the gap and leaves the
source route active instead of inventing a value. Typed links can carry
structured resource/API metadata even when the source result is not a dataset;
legacy `continuation_workflow_targets` remain restricted to verified dataset
outputs.

Both within-workflow bindings and cross-workflow handoffs resolve named
transitions only inside the active route's workflow-step segment. A successful
step from an earlier workflow with the same transition ID cannot supply a
current binding. Candidate-choice evidence must match the completed step's
recorded choice alias and reference that step's successful tool observation.
Zero/non-finite confidence and explicit failure envelopes are rejected.
Bindings preserve JSON types (including numbers, lists, and objects); required
null values or empty strings are missing values. The target tool schema still
validates the materialized arguments before execution.

A tool transition that asks the model to supply request-dependent arguments may
include a bounded `model_instruction`. The runtime adds this as method guidance
for that transition only; tool identity, schema, bindings, and execution
authority remain host-owned. Use it to keep discovery queries narrow when later
workflow steps will verify geography, periods, units, or other metadata.
The same field may guide a model-choice transition over host-returned candidates;
it only changes the comparison criteria, not the host-bounded candidate set.

The runtime requests a cross-workflow handoff only after replaying completed,
host-recorded transition IDs reaches the link's declared terminal state. A
successful structured result in the middle of a graph is ordinary workflow
evidence: it does not spend continuation budget or interrupt the next graph
transition. The completed-state replay is shared by graph continuation and
route handoff, and starts at the active route binding's workflow-step boundary
so prior workflow revisions cannot advance the new graph.

The host records each completed link and source-observation fingerprint in the
existing plan. The same link cannot replay against identical evidence, while
new verified output may continue within `max_continuations`. This history
survives plan-store resume. Budget exhaustion is traced as an incomplete,
resumable continuation; it never marks the chain complete. Graph-less targets
use the bounded action selector and the dataset A* materializer where
applicable. Graph targets start at their declared host-approved tool
transition, whose stable transition ID is retained in the plan. In both cases
completed source steps remain in plan history and the final-answer step waits
for the appended work. Join workflows remain eligible only when at least two
distinct datasets are present and the request selects that route.

A transition with a declared handled failure may also trigger a continuation.
The failed call remains failed; its host-recorded terminal outcome supplies the
link evidence. When the workflow was entered from a bounded candidate array,
the host carries that original handoff into the failure outcome and removes
identities already attempted by the target lookup tool. A recovery link can
therefore select another observed candidate without repeating discovery or
allowing the model to reconstruct an identifier. Exhausting the bounded
frontier ends recovery and leaves the source limitation visible.
Terminal model choices can retain the same host-verified entry handoff as
handled tool failures. A choice records its terminal state and source tool
observation; continuation resolution only accepts outcomes from the active
route segment. A continuation without `from_transition` can handle a shared
terminal state reached either by a tool failure or by a model choice, sharing
one persisted `max_uses` limit across both paths.

The OpenAlex full-text workflow offers `try_another_candidate` when the task
requires deeper evidence but the current record has no usable full-text
location. This is a model choice, not semantic routing in host code. The record
and abstract remain shallow evidence; absence of a URL is not an HTTP failure.
The same mandatory alternative-candidate link handles this outcome and declared
HTTP access failures. Abstract-only requests may still select
`answer_from_abstract`. When the bounded alternative is exhausted, synthesis
must disclose the evidence limits rather than imply full-text inspection.

The bounded synthesis/review projection retains failed-request URL paths
(without credentials, query or fragment) and host-validated terminal choices
with their source evidence. These are acquisition limitations and method
decisions, not successful content observations. Review can therefore distinguish
a rejected fetch from a record without a usable locator without guessing which
article a generic HTTP status belongs to.
An optional positive `max_uses` on a continuation link bounds transitions of
that link across the persisted plan history. If omitted, the global host
continuation budget is the only use limit. A link with no remaining candidates
or an exhausted use limit is not applicable and does not consume that budget.

The route binding, continuation history, bound entry steps and handoff snapshot
are committed as one plan operation. Final synthesis is made dependent on that
entry in the same operation. Restarting after this checkpoint restores the
selected route and candidate without repeating model selection. A handled
failure remains a satisfied dependency across route changes only when its exact
host observation is recorded in the durable continuation history.

A continuation link may set `returns_to_caller: true` to call a bounded child
graph. The route transition then records a host-owned return frame in the same
plan operation as the child entry. It retains the caller's exact route,
workflow revision, capabilities and procedures. The child uses the same plan,
scope and remaining runtime budget; call depth is limited to eight active frames. Once the child reaches a declared terminal state, a host-only return
operation restores the caller route. The continuation record prevents a
returned call from being replayed. A return does not convert an underlying
failed build or test into a successful verification result. Ordinary links
remain one-way and keep their existing behavior.

Calls currently originate at a declared terminal continuation. Returning restores
that caller. An optional `return_state` on a returning link resumes a declared
caller state; when omitted, the caller retains its terminal state and can finish
synthesis or consider its remaining declared continuations. This does not resume an arbitrary method phase or a
nonterminal graph node. Automatic method selection can still choose a free
method instead of this graph; configuring or selecting the graph is a separate
route decision.

The stack permits eight active calls. A called graph may declare further calls,
but cannot abandon its return point through a one-way continuation. On return,
the host records the child step interval and caller segment identity. Graph-state
and observation lookup exclude that interval from the restored caller while
retaining its evidence. Caller and child may therefore reuse transition names.
These rules are checked before the atomic route transition.

Host argument bindings carry an explicit lifetime. Execution constraints remain
applicable across routes; static entry arguments, selected candidate identities
and generated entry arguments belong to the current workflow route. A route
transition drops these route-local bindings before constructing the next entry.
This permits a different observed candidate for the same lookup tool without
weakening argument conflict validation or removing attempted identities from
plan history. The diagnostic source label does not determine binding lifetime.

Research keeps discovered candidate records separate from materialized sources
for budget accounting. `max_candidates` limits retained candidates and
`max_sources` limits sources; materializing a candidate consumes a source slot.
Follow-up executions preserve existing records while receiving a bounded new
allocation, rather than failing solely because an earlier turn filled a limit.

Host-provided read-only memory tools (`memory.search`, `memory.get`,
`memory.inspect`, and `memory.conflict_check`) remain ambient in a scoped route
when they are present in the host's tool catalog. They are not workflow write
authority; memory mutation tools remain subject to the route and memory policy.
This tool availability is separate from memory hits already attached to the
request, which research treats as materialized context rather than work that
must be reacquired.

Conversation compaction does not replace the workflow plan or research
workspace. The session host persists turn/checkpoint revisions via scoped
resource records; plans continue to own workflow state, and research continues
to own claims, sources, and chunk coverage. Context assembly carries stable
references and bounded summaries across turns. A summary never promotes model
text into a user instruction or makes an incomplete evidence set appear fully
reviewed.

`allowed_tools` remains accepted for v1 package compatibility. When semantic
capabilities are also present, `allowed_tools` can only narrow the resolved
tool set. New workflow packages should prefer capabilities.

## Thinking modes and factual grounding

A workflow's route and execution envelope determine its available tools.
The runtime thinking policy determines whether the current turn uses
`deliberate` or `research`. Workflow JSON can declare the optional
`preferred_thinking_mode` with either value. With `runtime.thinking_mode: "auto"`
the driver considers it after route selection, on resume and at a declared
workflow handoff. Explicitly selected thinking modes, host review availability,
maximum mode and escalation limits take precedence. A preference never lowers
an already higher mode or expands the caller's tool/revision budgets.
Allowing the research phase in an envelope is still separate from selecting it.

For a specified indicator, geography and period, deliberate can carry out
discovery, metadata checks, retrieval and calculation. Research is useful when
the request requires competing definitions, multiple sources or explicit
evidence cross-checks. In research mode mandatory workflow tool steps execute
before the deferred research pass consumes their evidence. Neither mode proves
that a dataset matches the statistical question.

The source implementation now supports declared `verification_checks` at
`before_tool`, `after_tool` and `before_answer`, and an opt-in
`require_declared_claims` draft contract. Required conditions must pass;
missing or unsupported evidence remains `unknown`. Tool success and semantic
verification are recorded separately. Successful API output survives a failed
after-check, but the guarded transition cannot complete or hand off.

Package v24 applies these controls to Eurostat: requested geography/period,
SDMX constraint tuples, returned dimension coverage and observation status.
Final numeric declarations refer to bounded host evidence handles and reuse
research's claims/evidence contracts in both deliberate and research modes.
Metadata membership does not prove that a model correctly understood the user's
intended indicator. Independent corroboration also requires actual source
comparison; multiple responses from one authority are not independent proof.

See [Workflow grounding](agent-workflow-grounding.md) for JSON, draft DSL,
scope/resume rules and the current validation record. The implementation and
direct model-free regression executables have been built and run; the connected
Codex MCP server has verified selected tools and existing materialized data.
That MCP surface does not expose agent workflow invocation or Eurostat API
operations, so it does not establish live route/gate/handoff behavior. A
workflow-level daemon run and Qwen model smoke remain outstanding. Historical
smoke results do not validate these new paths.

## Bounded workflow graphs

A workflow without `transitions` retains the v1 one-action behavior. A graph
adds `start_state`, `terminal_states`, and transitions with an `id`, `from`,
`to`, `cost`, and either a `tool` or `kind: "model_choice"`.

```json
{
  "start_state": "author_candidates",
  "terminal_states": ["works_retrieved"],
  "transitions": [
    {"id":"choose-author","from":"author_candidates","to":"author_selected",
     "kind":"model_choice","candidates":"/results"},
    {"id":"retrieve-author-works","from":"author_selected","to":"works_retrieved",
     "tool":"openalex.listWorks","arguments":"{\"filter\":\"author.id:$choice\"}"}
  ]
}
```

The host validates the graph at import: IDs and JSON templates must be valid,
terminal states have no outgoing transition, and every declared state must
have a path to a terminal state. Route compilation then rejects any graph tool
outside the resolved execution envelope.

Model choices may instead declare a bounded, host-owned `choices` array. Each
choice has an `id`, a short description, a destination state, and optional
`requires` JSON pointers that must exist in the preceding observation. Tool
transitions may bind scalar strings from the current or a named completed
transition observation into argument JSON pointers. A missing required source
fails closed; it never becomes a model-invented value. Bindings can name the
source transition with `from` and mark an unavailable value optional with
`required: false`.

For candidate arrays, `candidates` points to the host-returned array and the
optional `candidate_id` points inside each row to its stable string identity
(default `/id`). This supports catalogues whose canonical key is named `code`
without copying or rewriting the source rows.

When a start-state tool transition has a complete, static `arguments` object
that validates against the resolved tool schema and has no observation
bindings, the host materializes that exact call directly. The model is not
asked to select the already-fixed tool or echo its arguments. This lets a
workflow pin representation parameters such as `web.fetch`'s `accept` without
making them model guesses. Invalid fixed arguments fail route materialization
closed. Eurostat's catalogue workflow uses this for its English TOC request
(`accept: text/plain`, bounded `max_bytes`); the next transition binds the
returned resource reference into `dataset.inspect`.

A model-supplied tool transition may declare a nonempty `model_argument_fields`
array containing unique top-level tool input names. The model sees only these
fields in its input contract and compact DSL grammar. Host bindings remain
separate and the complete execution contract still validates the resulting call.
Omitting the array preserves the existing tool input contract. Unknown field
names are configuration errors. Argument repair uses the failed transition's
same field restriction.

A declared choice may include a bounded ECMAScript `request_pattern`. The
choice is offered only when the request text matches the pattern, in addition
to its observation prerequisites. This is a lexical prerequisite for available
input values. The model still interprets the user's intended constraint.
Patterns are validated during package import and preserved in plan storage.

A workflow can begin with a `model_choice` using declared choices whose targets
are tool entry states. Entry selection includes a bounded, one-sentence decision explanation before
the choice ID in compact DSL. Generation traces retain this explanation. The
host records the selected choice and persists the resolved entry state with the plan. Topic interpretation and provider-specific
parameter choices belong in workflow declarations.

A dataset-family handoff after `dataset.inspect` carries a single host-issued
dataset identity into tools whose `dataset` input is typed as `dataset_ref`.
The model-facing contract omits this bound input. Explicit bindings retain
precedence. Multiple source references and multi-input operations keep their
existing selection rules. Partial query results do not implicitly replace the
materialized source identity.

The starter package includes `workflow://dataset/group-count` for row counts
by a single category column. It reads the resolved dataset schema, asks the
model to select an observed column name, and binds that selection to the
existing `data.aggregate` operation with a row-count measure. Source workflows
can link to this method using the materialized dataset reference. Its counts
cover the selected dataset, including any page or sample limits inherited from
the source.

`dataset-group-count-v1` and `dataset-join-v1` are standalone blueprint entries
for the shared method catalog. Their selection descriptions cover files, SQL
results and API results. They bind only generic dataset workflows; grouped
counts require an available dataset, while joins require two available datasets.
They do not require an OpenAlex provider or an OpenAlex continuation link.
Existing dataset handoffs from web research, literature/entity search and
Eurostat retrieval also declare grouped counts as an eligible continuation,
subject to the same dataset-context and capability checks.
Eurostat retrieval offers those methods optionally after its required metadata,
dimension, status and returned-code checks have passed. A retrieval-and-inspection
request can finish with the verified rows instead of being forced into another
analytical query.
The optional continuation decision receives the same bounded numerical evidence
projection used by final synthesis, rather than only a materialization receipt.
Compact optional-continuation selection declares `complete` explicitly. A
complete decision omits the workflow identifier; an incomplete decision must
choose a permitted continuation. Required continuations do not expose this
finish option.

Both dataset analysis and grouped counts declare `data.aggregate` as numeric
evidence. The existing grounding path retains executed arguments and evidence
locations for verification and adds named returned records with their source
identity to compact-DSL answers. The model supplies the qualitative summary;
the host supplies the exact numbers and row context.

A tool transition, at entry or later in the graph, may set `model_supplies_arguments: true`. The
workflow still fixes the tool and validates its host-owned seed arguments, but
the bounded action selector may add request-dependent arguments. This is
intended for safe interpretation such as searching a materialized catalogue;
the selected code still has to come from the query's host-returned rows before
the following model-choice transition accepts it.

The OpenAlex full-text evidence workflow uses this seam after `getWork`: the
model chooses between answering from the abstract and fetching full text. The
fetch option is offered only when the returned work record contains an
open-access PDF URL. Fetch, inspect and read are then host-materialized steps;
the model does not repeat or construct the URL. `resource.read(text)` tries the
PDF text layer first; where the host explicitly configures both the page-image
renderer and Tesseract plus a nonzero page cap, it falls back to sequential OCR
only when direct text is unavailable. Partial page coverage is reported as a
limitation on the derived resource; if no text is recovered, the read remains
unavailable rather than fabricating evidence. The workflow opts into
`resource_read_policy: chunked`: after a successful text read whose derived
resource exceeds the chunk budget, the runtime yields before final synthesis.
The host reads each byte range and gives its actual text to a separate,
tool-free extraction generation with a bounded token budget. The model returns
flat `status: no_findings` or one exact, task-relevant `finding` quote (up to 20
words). The host verifies that quote against the active slice and stores it as
both the finding and its evidence; later synthesis makes the interpretation.
The host parser enforces the DSL and word limit; only a verified quote can be
recorded or advance the cursor. Generic process chatter, invalid DSL, and a
quote absent from the active slice do not count as processed. Final synthesis uses
the ordered validated findings and source provenance instead of reattaching
the complete text. The typed resource reference comes from the read adapter's
actual text descriptor (including PDF/OCR-derived text), not by parsing the
tool's JSON output. Small resources retain the ordinary single-read path.

The `resource-document-analysis` starter is revision `v7` and its path/graph
are revisioned accordingly. For an initial upload orientation, the host now
selects this route directly and materializes a read-only final-response plan;
it does not ask the model to classify tool families, choose a workflow route,
or select a resource tool before reading. The host's typed resource binding
and bounded resource reader own acquisition. The model first participates in
bounded chunk extraction and then synthesizes the validated findings.
`resource.read` is the only mandatory capability. Resource metadata,
document-table inspection and dataset inspection are optional enrichments, so
a missing optional processor does not make ordinary text orientation
ineligible. Binary inputs (including DOCX/PDF) are converted by the configured
resource processor before chunk planning; the model receives only the derived
readable representation. Orientation requires complete validated coverage.
If processing or a chunk fails, the runtime reports the limitation and does
not treat metadata inspection as a content read. Selected document reviews
use a host-generated Markdown projection of the selected blocks plus immediate
neighboring blocks, avoiding a full document dump into the prompt.

If reflection subsequently requests research, the runtime can seed its
research workspace with those validated finding/quote pairs and their source
byte ranges. Before any new acquisition is scheduled, the bounded research
assessor evaluates this materialized evidence against the open gaps and the
normal source-count/comparison requirements. Unaccepted findings leave the gap
open for research; ambiguous multi-gap findings are not assigned automatically.

Chunking applicability is intentionally about text consumption, not every
workflow that happens to produce a resource:

- OpenAlex full-text evidence and resource/document analysis explicitly opt in
  to `chunked` text reads. Binary inputs such as PDF or DOCX first pass through
  their configured text processor; the resulting text descriptor is chunked.
- Web research optionally resolves `resource.read`; if the workflow reads a
  fetched resource and is configured for chunked reads, the same host-read
  extraction path applies. A bounded `web.fetch` excerpt alone does not start
  chunk continuation.
- Dataset analysis, OpenAlex record/search workflows, and OpenAPI onboarding
  remain structured: use dataset operations, bounded API projections/pages,
  and the OpenAPI catalog builder rather than splitting their JSON or tabular
  contracts into text chunks.

Workflow definitions default to `resource_read_policy: single_range`. Only a
workflow that explicitly declares `chunked` can trigger full-text continuation
from `resource.read`; each plan is limited to one chunked parent resource. If a
second distinct resource is requested for chunking, the runtime fails with a
clear new-plan requirement rather than mixing evidence or checkpoint lineage.

Workflow-produced text resources are handed to the same host-owned chunk
controller as attached text resources. Multiple chunk parents within one plan
remain unsupported because checkpoint/provenance currently tracks one parent
at a time.

At runtime, bounded Dijkstra search (A* with a zero admissible heuristic)
chooses the least-cost host-declared path. A `model_choice` is the only model
decision inside that path: it receives a bounded list of IDs from the previous
host observation and must return one of them. The selected ID is recorded on
the next tool step and may replace `$choice`; `$from_step: "$previous"` binds
the preceding completed host step. The model cannot invent an identifier,
tool, URL, or transition.

## Source code workflow starters

The general starter package `docs/examples/agent-bootstrap-workflows-v1.json`
(version `v30`) includes two code-analysis workflows:

| Workflow | Blueprint | Intended result |
| --- | --- | --- |
| `workflow://code/overview` | `code-overview-v1` | Bounded repository orientation, capability availability and explicit semantic/text-fallback limits |
| `workflow://code/entry-point-investigation` | `code-entry-point-investigation-v1` | A selected definition, one-hop semantic call relationships, source inspection and remaining uncertainty |

Both use `code-analysis-evidence-v1`. Code navigation uses the canonical
`code.*` family; compiler/test/crash output remains in `diagnostics.*`. The
host resolves the repository and checks required capabilities and context.
Importing definitions does not create a semantic provider: `code.inspect`
reports actual operation availability, and missing call support is a limitation.
The graph presents static relationships rather than executed behavior.

These definitions become available through the existing configured bootstrap
import. Their presence in the repository does not show that a running daemon
has imported them or that a model has selected/executed them. Provider binding,
projection and current verification limits are described in
[Source Code Analysis](code-analysis.md).

## Current implementation boundary

The route compiler evaluates workflow capabilities and host-context
requirements generically. The starter library covers these host-tool domains:

- Dataset analysis and quality, including `data.query`, `data.filter`,
  `data.aggregate`, `data.transform`, and the descriptive/statistics tools.
- Multi-dataset joins through a separate route that is eligible only when the
  host reports at least two scoped datasets. Join inputs must resolve to two
  distinct host dataset identities.
- Repository inspection, with read-only search/read capabilities.
- Repository change and regression repair, with workspace patching plus
  sandbox-backed build/test capabilities.
- Resource/document analysis, including host-resolved resource reads and
  structured document tables.
- Web research, gated by the host's network policy and limited to the safe
  search/fetch tools.
- OpenAPI onboarding, which fetches a JSON specification into a host resource,
  admits anonymous read-only operations, and exposes those operations on the
  next turn. The route's optional `openapi.read` capability resolves against
  the newly registered provider so the same workflow can continue safely.
- Configured scholarly research through OpenAlex. A static provider is exposed
  at host startup; its workflows therefore require `context.openapi.available`
  and do not repeat dynamic API onboarding.
- Eurostat statistics through a bounded chain: catalogue TOC TSV discovery,
  SDMX dataflow/DSD/code-list/constraint resolution, then Statistics API
  retrieval. The JSON-stat response becomes an ordinary provenance-bearing
  dataset and continues through the generic dataset analysis/quality workflows.
  These starter procedures and blueprints are imported from the JSON package;
  the host supplies generic safe XML/JSON normalization and query serialization.
  Package v24 declares terminal-state links from catalogue discovery to SDMX
  metadata resolution and from inspected metadata to data retrieval. The
  data-retrieval workflow now uses the same typed continuation-link contract
  for its handoff to dataset analysis, quality, or join; it no longer relies
  on the legacy dataset-only target list. These are host-validated route
  transitions, not proof that a model correctly interpreted every statistical
  definition. In particular, `dataset.inspect` materializes SDMX records but
  does not itself decide that a selected geography, time, unit, or measure is
  semantically compatible with the user's request; that limitation must remain
  visible in the final answer and is a separate verification seam. The
  catalogue workflow now runs `dataset.schema` after materialization and
  before handing the dataset to the metadata workflow, so the model sees the
  actual catalogue columns rather than guessing field names. Its route-bound
  procedure restricts catalogue filtering to one title substring; requested
  geography and period are checked later against SDMX metadata, not as
  guessed catalogue predicates. The metadata graph runs a model-parameterized bounded `data.query` over the
  host-materialized catalogue. Package v85 lets observed sample rows enter the
  existing `choose-dataflow` candidate selection directly. Sampling remains
  discovery evidence: the selected code must still pass the ordinary SDMX
  metadata, geography, period and unit checks before retrieval. Empty samples
  cannot select a candidate; reformulation and bounded completion remain
  available when no observed candidate fits. Its compact DSL accepts `where: title
  "population density"` as a host-defined case-insensitive `contains`
  predicate; explicit operators remain available for other comparisons. The
  Package v72 adds a model-owned recovery decision after catalogue queries.
  Empty rows disable candidate selection but still permit inspection of the
  original catalogue schema, a five-row sample, a reformulated query, or a
  terminal `catalogue_unresolved` outcome. Inspection is bound to the original
  catalogue handoff, not a derived query result. Schema/sample choices are
  bounded to one use per decision and search retries to two uses per decision;
  ordinary execution budgets also apply. Nonempty sample rows can be reused
  by the same candidate selector as catalogue query results.
  A query with no matches is a successful observation, not a fabricated tool
  failure, and the host does not rewrite the model's predicate. Arguments
  selected by the model for an explicit linked entry belong to that entry's
  persisted step. They do not become route-wide constraints on later calls to
  the same tool; declared handoff bindings and host constraints remain active.
  Package v73 narrows `dataset.sample` from the latest successful empty query
  of the same dataset when that query has one text equality/contains predicate.
  The original query is retained unchanged. Samples first use case-insensitive
  substring matching; if empty, they rank lexical suggestions from at most 256
  observed rows using bounded ASCII token edit distance. The sampling result
  identifies the method, field, text and scan limits; suggestions do not establish
  semantic equivalence or availability. Backend scans remain bounded to 10,000
  rows, so an empty sample never proves absence. Explicit `match` arguments
  override this automatic basis; multiple predicates are not silently relaxed.
  Dataset schema/sample reads opt into the existing workflow read-reuse guard:
  identical arguments reuse retained evidence until an intervening write. A
  changed sample basis permits another read. Repeated reads feed the existing
  bounded no-progress choice recovery rather than issuing another backend call.
  Package v74 aligns Eurostat's analysis and quality handoffs with the v4
  workflows supplied by the starter bundle; join remains v2. The regression
  check resolves every continuation link to a locally supplied workflow against
  its actual revision. External-package targets remain supported by the general
  package contract.
  The query supports case-insensitive text
  `contains` predicates, so the original request can narrow titles before the
  model chooses only among returned `/code` values; it then retrieves that
  code's SDMX dataflow using Eurostat's fixed dataflow version `1.0` and
  bounded `references=children`. Both SDMX responses are retained as
  provenance-bearing resources; OpenAPI returns a compact resource handle
  rather than duplicating complete XML in the 16 KiB model-facing tool result.
  `dataset.inspect` uses the shared bounded SDMX-XML importer to materialize
  the dataflow/DSD and ContentConstraint records. The graph requests the
  dataflow's version-1.0 ContentConstraint after inspecting the DSD. Versioned
  DSD IDs and codelist references come from the dataflow response; the
  constraint dataset contains dataset-specific allowed values.
  The SDMX endpoint rejects `lang`, so it is not sent. The
  accepted choice is persisted as host-validated structured evidence and is
  bound into the `eurostat.getData` transition; it is not recovered from
  free-form model text. The retrieval graph then runs the fixed API operation,
  binds its returned resource reference into `dataset.inspect`, and only after
  materialization becomes terminal can the ordinary dataset-analysis or
  quality workflow continue. Each handoff revalidates its declared target and
  execution envelope.

  Earlier traces predate the declared verification gates. A failed Qwen run on 2026-10-16 selected the
  ENP-East-only `enpe_demo_r_d3dens` candidate for a Sweden request, then
  emitted metadata URLs as `geo` values. The API returned HTTP 200, but the
  unfiltered JSON-stat was rejected by `dataset.inspect` at the bounded
  Cartesian-cell limit. That exposed the missing candidate/constraint check; see the audit
  trace under `var/codex-mcp-tool-audit/` before treating this model path as a
  successful end-to-end workflow.

  The full 2026-10-16 Qwen Instruct trace completed catalogue materialization
  (12,241 rows, 48 batches), dataflow and ContentConstraint retrieval, JSON-stat
  fetch, and dataset materialization. The selected `demo_r_d3dens` has a regional
  title but contains a valid national aggregate: saved constraints include SE,
  2020, A and PER_KM2, and the JSON-stat response reports Sweden, 2020 and 25.2
  persons/km2. The initial audit's claim that this selection was wrong based on
  its regional title was incorrect. Package v23 replaces the overly restrictive
  title instruction with metadata-based coverage guidance. The metadata graph's
  terminal state is named `metadata_materialized`, not `dimensions_and_codes_verified`,
  because inspection does not implement a semantic verification gate.
  Final answer generation still stopped at context pressure. Package v24 adds
  declared host checks for the constraint and returned codes, but their build,
  model-free and model verification remain pending. The final-context budget
  still needs follow-up. See
  `var/codex-mcp-tool-audit/eurostat-qwen-20261016-v16-run22/qwen-e2e.log`.

The starter blueprint, procedure and workflow for this path are imported from
[`agent-bootstrap-workflows-v1.json`](../examples/agent-bootstrap-workflows-v1.json).
The blueprint binds `workflow://openapi/resource-onboarding`; the workflow
requires `web.fetch` and `openapi.connect`, and adds available read-only API
operations through an optional capability after admission. The model receives
the fetched resource handle from `web.fetch`; the host owns operation discovery,
policy filtering and the next-turn tool view.

OpenAPI HTTP failures retain retryability and a status-specific failure class:
invalid request/input (400/405/415/422), host credentials or access policy
(401/403), missing resource (404/410), timeout/conflict/size-limit, and
transient service/rate-limit failures (408/425/429/5xx). Retry guidance is
host-derived from `Retry-After` (delta seconds or HTTP date), standard
`RateLimit`/`RateLimit-Reset`, and common `X-RateLimit-*` / `X-Rate-Limit-*`
headers. The runtime reports the observed delay and headers; it does not
automatically replay a request or let the model choose a retry time.

## Host-configured template libraries

`bootstrap.libraries` installs reusable methods independently of execution scope:

```json
{
  "bootstrap": {
    "libraries": [
      {"id": "shared-methods", "package": "methods.json", "level": "host"},
      {"id": "team-methods", "package": "team.json", "level": "namespace", "namespace_id": "team-a"},
      {"id": "project-methods", "package": "project.json", "level": "project", "namespace_id": "team-a", "project_id": "study"}
    ]
  }
}
```

Host libraries are eligible in every authenticated namespace; namespace and
project libraries require the corresponding caller identity. Package paths are
relative to the host configuration file. Changes require a daemon restart.
`bootstrap.package` and enabled `investigation.workflow_package` remain supported
as reserved host libraries `bootstrap.default` and `investigation.default`.
Do not repeat these reserved IDs in the explicit list.

Each import has an immutable content fingerprint and origin-qualified definition
IDs. Its manifest and canonical package are retained in the existing resource
store under the internal `llama-agent-host` / `bootstrap` authority. Ordinary
sessions cannot read that receipt. Startup verifies preserved definitions before
publishing a candidate snapshot. New tasks use the current package; existing
tasks remain bound to their preserved package revision while its library remains
enabled. Removing a library prevents execution and resume; it does not erase
historical tasks, evidence or reports. Ordinary read permissions still apply.

Logical candidate names are qualified as `library-id:blueprint-id`. There is no
implicit project-over-host override. Blueprint/workflow/procedure resolution and
workflow handoffs stay within the selected package revision. Templates are not
copied into each caller's namespace. A task instantiated from a shared method
still has its caller's namespace, project, session and requested execution scope;
its tools and data retain ordinary authorization. New automatic task IDs include
the complete namespace/project/session/turn identity through a stable digest;
existing task IDs are preserved. Generic plan scope matching is
unchanged. Library eligibility grants access to methods, not to other users' data.

The deterministic `test-agent-template-library` and
`test-agent-template-library-store` CTests cover configuration, namespace/project
eligibility, receipt isolation, registration, route compilation, caller-owned task
instantiation, exact revisions, retries and deactivation. The separate
`scripts/test-agent-template-library-smoke.py` uses a real model and production
daemon with a minimal clock workflow in two namespaces, then restarts against the
same Cozo and resource stores. It preserves requests, responses and logs in the
specified work directory. `--declared-step` uses an explicit workflow tool
transition to verify the library path separately from model action selection;
the default mode also exercises model-selected arguments. The restart phase
resumes an interrupted active task through the existing automatic plan selector. It does not replace
domain workflow or browser smokes.

Validation on 2026-10-24 passed the ten selected deterministic contracts and a
Vulkan/Qwen2.5-1.5B declared-step smoke across two namespaces. An interrupted v1
task resumed through automatic plan selection after a v2 import, consumed its
preserved observation and did not repeat the completed clock call. The separate
model-selected-arguments variant failed on duplicate scalar `timezone` fields;
that DSL-generation/cardinality issue is not repaired by library registration.

The older CLI import path remains namespace-global without a project identity
and project-scoped with one; it does not create a cross-namespace host library.
Session/turn-level package libraries are not supported. Use host configuration
for the explicit shared library levels above.

## OpenAlex starter library

[`agent-host-config-openalex.json`](../examples/agent-host-config-openalex.json)
is a least-privilege static provider example: it loads the generated OpenAlex
spec and provider fragment at host startup and exposes only list/get operations
for works, authors, institutions and topics. This is distinct from `workflow://openapi/resource-onboarding`,
which remains the path for an API supplied during a conversation.

For a host that wants both the static provider and the starter library, use
the host config together with the package import. With no project identity the
package import is host-wide in its namespace; the OpenAlex provider itself is
also host configuration, not a session registration.

```sh
llama-agent --config docs/examples/agent-host-config-openalex.json \
  --agent-import docs/examples/agent-bootstrap-workflows-v1.json \
  --agent-runtime "Find recent work on retrieval-augmented generation"
```

The starter package supplies five configured-OpenAlex workflows and matching
blueprints:

- `workflow://openalex/work-search` for bounded scholarly-work discovery.
- `workflow://openalex/work-lookup` for an OpenAlex ID or DOI-backed metadata
  check.
- `workflow://openalex/literature-review` for a transparent candidate set that
  remains available as a host resource and can optionally be exported.
- `workflow://openalex/entity-filtered-work-search` for title/text discovery
  and bounded works search by a resolved author, institution or research topic,
  optionally combined with publication-year filters.
- `workflow://openalex/full-text-evidence` for a known work where metadata and
  abstract are interpreted first, followed only when needed by a fetch of an
  OpenAlex-returned open-access location into a host resource.

After materializing a work search, the model chooses a declared remaining
method: grouped row counts, other dataset analysis, quality, join, full text,
or discovery complete. Terminal method choices scope required continuation
links; choosing a method is not followed by another optional finish decision.
Group counts reuse the generic dataset method; source bindings retain
the materialized acquisition behind the host-validated choice. No provider
selection or question interpretation is added to the host.

The entity workflow resolves a human name through the corresponding OpenAlex
collection and uses only an ID returned by that operation. For research areas,
it searches the Topics collection, then filters works with `topics.id:T…`.
Work records expose up to three assigned `topics` plus `primary_topic`; use
`primary_topic.id` only when the request specifically asks about the top-ranked
topic. The works `search` parameter searches title, abstract and other text,
and `display_name` is the returned work title. The host bounds each request and
the workflow reports that the resulting candidate set is not exhaustive.
The `max_pages` transition directive is generic: any imported workflow can
enable bounded cursor collection on a read-only OpenAPI tool transition. The
OpenAPI catalog supplies the declared item/cursor response paths, optionally
through the operation's `x-agent-pagination` metadata. No OpenAlex-specific
workflow name or blueprint binding is required. Other pagination methods are
reported as unsupported for automatic collection and remain single-request.

The bundled work-search and literature-review workflows use one bounded
OpenAlex page. OpenAlex now requires a configured API key for cursor requests
beyond the first page, so the unauthenticated starter profile does not request
hidden follow-up pages. An installation that configures the required
authentication can import a workflow with generic `max_pages` collection.
SQLite and Cozo preserve that transition limit across restarts. The host then
records page and HTTP provenance, materializes the combined raw JSON as a
resource, and sends it through the existing chunked-read path. A page cap,
missing/repeated cursor, or later-page failure is marked `complete: false` with
a stop reason. No request is retried automatically, and a bounded result is
never described as exhaustive.

The full-text workflow is deliberately layered. `openalex.getWork` supplies
identity, bibliographic metadata and declared open-access locations. The host
projects OpenAlex's inverted abstract index into bounded `abstract_text`; the
stored provider response remains unchanged. A bounded host choice lets the model decide
whether the abstract answers the request or whether the question requires
methods, results, conclusions or limitations. When a returned record exposes an
open-access file, the host projects `full_text_url`, preferring
`best_oa_location.pdf_url` and falling back to `content_url`. It binds that
exact returned value to `web.fetch`; the model does not repeat or invent a URL,
and a `landing_page_url` is not treated as the content URL. Fetch, inspect and
read are then workflow-materialized steps.
If a declared 401, 403, 404 or 410 prevents fetching that content, the starter
workflow retains the original bounded search handoff and continues with a
different, untried host-observed work identity while continuation budget and
candidates remain. It reports the access failure when no candidate succeeds.
`web.fetch` stores the authoritative fetched body as a typed host resource,
rather than a text-preview wrapper. Text/HTML/XML can be read directly; a PDF
can use the existing host text-representation processor through
`resource.read`. A truncated body or unavailable text representation remains a
reported limitation, never evidence of an unobserved section.

The model-backed continuation smoke can be run in either runtime mode:

```sh
LLAMA_AGENT_THINKING_MODE=deliberate ./scripts/test-agent-openalex-fulltext-model-smoke.sh
LLAMA_AGENT_THINKING_MODE=research ./scripts/test-agent-openalex-fulltext-model-smoke.sh
```

Both keep full agent/generation traces. The research run additionally verifies
that resource-backed observations from the selected workflow are seeded into
the existing research workspace and become recorded evidence. It requires an
extractable source representation to meet research evidence coverage; if a
fetched PDF has no bounded text representation, the run must fail closed rather
than report research evidence. With OCR configured, its bounded derived text
can enter the same evidence path; capped or failed OCR remains explicitly
partial and must not be described as complete coverage. The model smoke
configures the bounded local PDF/OCR processors so it exercises the production
`resource.read` chain rather than manually invoking renderer and OCR as separate
smoke-only steps.

They share the OpenAPI read capability but carry different procedures,
constraints and plan steps. In particular, search ranking is not treated as a
quality judgement, and a bounded result page is never presented as an
exhaustive literature review. The route compiler admits them only when the
host has already registered an OpenAPI read tool; a host without OpenAlex sees
neither route as executable.

The live smoke has three independent modes: resource acquisition,
conversation-time OpenAPI admission, and automatic configured-provider
startup. The last proves that a host configuration loads the OpenAlex contract
and exposes `openalex.*` tools before a model turn:

```sh
./build-agent-vulkan-cozo/bin/llama-agent-web-openapi-live-smoke \
  --mode configured \
  --config docs/examples/agent-host-config-openalex.json
```

Dataset analysis/quality/join, resource/document analysis and web research
declare `artifact.export` as an optional capability. The route receives it only
when the selected tool profile exposes the host-backed exporter. Export remains
an explicit user-requested action; it is not an automatic terminal step.

The dataset A* adapter accepts every data operation above when explicit
host-bound operation arguments are available. It does not invent predicates,
aggregate measures, transforms, or join keys. If those semantic arguments are
not already bound, materialization yields to the ordinary planner, which can
select among all operations allowed by the route envelope. Join materialization
adds separate host-resolved left/right dataset selections and schema checks.
In this case the selector does not persist the blueprint's generic template as
a task. It defers plan creation to the ordinary planner and carries the selected
route binding into that new plan, while the route-scoped tool view remains the
authority for both model-visible tools and execution. The plan also retains the
selected workflow definition and blueprint ancestry so route revalidation and
workflow continuation remain available after the fallback.

The resource/document workflow keeps table discovery and materialization
host-owned. After successful tool results, its A* continuation may append a
host-bound data operation using a typed reference to the completed
`document.table` dataset output. It never chooses table names or operation
arguments. Without a host-bound operation, ordinary planning continues within
the same route and envelope.

## Report composition

Report composition is a host-owned workflow transition, not a synchronous
model tool that hides several generations. A bootstrap package may declare
versioned `artifact_profiles` and an `artifact_compose` transition for each
section. The runtime materializes one resumable `artifact_compose` plan step per
transition; section generation therefore has ordinary step identity, tracing,
budget handling and resume behavior. The starter example is
`docs/examples/agent-bootstrap-workflows-v1.json` (`research-report-composition-v1`).

Before the first report section, the host persists one immutable, versioned
`artifact_snapshot` observation. It projects current plan observations,
assumptions, dataset/resource provenance and, when present, the matching
Research Workspace checkpoint: objective, source metadata, evidence statements
and relations, source locations, comparisons, coverage and gaps. The snapshot
retains workspace/checkpoint identity and fingerprints these fields. Later
sections and export reuse it instead of silently reading newer observations.
This is a frozen report input, not a replacement for the research workspace or
source resources.

The model writes each section using the request's selected output format. The
default compact DSL allows repeated blocks and an explicit empty result:

```text
block: observation
text: A concise statement grounded in the supplied source snapshot.
evidence: host-evidence-id
source: resource-uri-or-observation-id
```

An empty section is `status: no_findings`. A JSON-selected model returns
`{"status":"findings","blocks":[...]}` or
`{"status":"no_findings"}` with the same block fields. Each profile section
declares allowed block kinds. The host provides short handles such as `E1` and
`S1` in a budgeted, JSON-escaped evidence view, maps them back to canonical IDs
after generation and records references omitted by the context budget.
That view is intentionally smaller than the frozen snapshot: it carries a
bounded objective and coverage state, then prioritizes compact source/evidence
pairs (`source_handle`, title; `evidence_handle`, linked `source_handle`,
grounded text, support relation and verification state). Long host IDs,
duplicated resource URIs and full snapshot fingerprints stay in the immutable
host snapshot rather than consuming the model's evidence budget. Full gaps and
omitted-reference provenance remain host-side; only records actually present
in the view can be cited by the model.

The host owns section/block IDs and checks reference integrity against the
frozen snapshot. It preserves research evidence relations and marks generated
prose unverified unless the source workspace provides a relation; linked
support is still not proof of entailment. Unknown references, contradictions,
missing required sections, critical source gaps and recorded context omissions
make report coverage incomplete. Sections are stored as host-authorized plan
observations with the snapshot fingerprint, so resume reuses validated output
without generating or appending it twice.

Profiles may set `required` (default `true`) and `evidence_relations` per
section. A required `no_findings` result completes the section but adds an
explicit coverage gap; it does not assert that the phenomenon is absent. An
optional empty section does not itself reduce coverage. Starter research
profiles require `findings` and make `limitations` optional. Contradictions,
critical source gaps and other report-level coverage issues still count even
when the optional limitations section is empty.

Section preparation records relevant, included and omitted references, with a
host-owned omission reason. With no relation filter, all workspace evidence is
relevant. A configured filter selects related claims/evidence and retains
contradicting or qualifying evidence for selected claims. Relevant records
omitted for budget or access make coverage incomplete; records outside the
declared section filter are reported separately and do not. Evidence excerpts
are kept as complete records rather than silently clipped; records that do not
fit become explicit omissions. The same scoped reference index validates both
handles and canonical IDs, so a model cannot cite a snapshot record that was
not included in its section input. Evidence/source pairs must also agree with
the frozen provenance relation. Dataset references are recognized by the same
index and validator.

Only handles whose records fit in the section context are accepted for that
generation. `no_findings` remains available when evidence supports another
section but does not directly address this section's purpose. Generated block
text is constrained to one short, complete sentence. If syntax or a reference is invalid, the runtime makes one bounded,
targeted repair generation; a second invalid response leaves the step
incomplete. Research source coverage and report coverage remain separate:
the export's `coverage_complete` is false when required sections, references,
or relevant context are missing, even if the research workspace's own coverage
was complete.

The final declared `artifact.export` transition builds linked resources for
the frozen source snapshot JSON, structured report JSON and deterministically
rendered Markdown. DOCX is an optional export through the existing
Markdown-to-DOCX resource processor. Resources use project scope when the
active project exists, otherwise session scope, and lineage links snapshot,
report and rendered output. Export is explicit in the workflow; it does not
happen merely because a profile exists.

DOCX export is available only when the host enables `resources.processor_policies.docx.text`,
Pandoc is installed at the configured executable, and `sandbox.workspace.root`
points to a writable host workspace. The processor runs as the bounded
`resource.processor.pandoc` class with artifact-only filesystem access and no
network; an explicit sandbox class can further restrict its limits. Without
this host setup, Markdown and structured JSON publication remain available,
but a requested DOCX export fails as unavailable rather than silently
publishing Markdown in its place.

Profiles define presentation and coverage, not tool authority. Workflows
orchestrate and resume sections; blueprints/routes select the method;
`artifact.export` publishes the composed result. A published report revision is
immutable; a deliberate recomposition creates the next revision with a link to
the previous one. The workflow may provide a stable `report_id` when a new
composition continues an existing report; a changed frozen snapshot increments
the content revision. Re-exporting the same snapshot, including in another
format, keeps the revision. Export uses deterministic cache keys for the
snapshot, document and Markdown, verifies exact bytes before reuse, and writes
a publication manifest last. Retries therefore reuse verified resources and
cannot advertise a partial publication as complete. The manifest and successful
tool observation retain the revision and resource references.
The first-party Document Editor MCP App can create user-authored documents and
new immutable report revisions while the original research evidence remains
authoritative. Changed text is unreviewed even if old references remain
attached. Review happens in a normal daemon turn; a proposed patch is never
applied until the user approves it against the still-current revision.
Simultaneous multi-user collaboration is not included. See
[Document editor MCP App](document-editor.md).

When a completed `artifact.export` returns the structured report and Markdown
resource references plus `coverage_complete`, the host also constructs the
conversation's completion message from those verified fields. It does not run
a second free-form draft that could replace explicit coverage gaps with a new
unsupported report. If those fields are absent, normal response generation is
left unchanged.

The full-trace Qwen smoke for this route is
`scripts/test-agent-report-composition-model-smoke.sh`. It runs with GPU
auto-fit and writes its log under `$HOME/llama-agent-smokes/` by default (or
under `LLAMA_AGENT_SMOKE_WORKDIR` when explicitly set). Its empty-source case
checks that the host freezes the snapshot, executes every section transition,
publishes through `artifact.export`, and retains incomplete coverage rather
than inventing citations. It verifies the publication manifest, persisted
report/Markdown resources and host-built completion summary. This remains a
grounding-boundary check, not evidence of report quality on populated research
data.

`scripts/test-agent-report-composition-sourced-model-smoke.sh` exercises the
populated path with two synthetic source files. It uses persistent Cozo plan,
memory and resource-metadata databases plus filesystem-backed resource blobs,
then starts the MCP stdio server as a separate process against those same stores
and issues the standard `resources/read` requests for both the structured
report and Markdown. The smoke checks the returned URIs, the fixture date, and
the report's structured source bibliography / Markdown `Sources` section. This
readback uses the MCP resource endpoint directly rather than asking a second
model turn to plan a read, so it tests persistence and authorization without
adding model-planner variability. The generation trace and MCP wire readback
are saved separately in the smoke work directory. The synthetic fixtures are
not historical authorities.

Publication rechecks stored blocks against each section's included references
and allowed block types. A canonical reference in the wider snapshot cannot
bypass that selection. Stored `no_findings` results cannot also contain blocks.
The bibliography reuses a research source when a plan observation refers to the
same resource with a compatible fingerprint, retaining the research metadata
instead of emitting a duplicate resource citation. Empty optional sections state
that no findings were produced; they do not assert that a phenomenon is absent.
Documents record `markdown_renderer_version` (currently 3). Documents without
that field retain version 1 rendering, so existing publication manifests remain
verifiable. Format changes reuse the published document, including its renderer
version and bibliography, rather than reconstructing an existing revision.

New source bibliographies retain separate `original_uri`, `resolved_uri`,
`resource_uri`, `file_name`, `source_provider`, `source_operation` and
`request_summary` fields. Markdown and its derived DOCX show separate Original,
Retrieved from (when redirected), and Saved source links. Titles fall back to
the available filename, provider/operation, original URI, then source identity.
No external address is inferred from a provider name. An API endpoint is shown
when retained by the host; otherwise the saved result and available request
arguments remain the reference. File names do not imply an external URI.

The bounded request summary comes from host-retained executed arguments,
including nested filters, search terms and periods. Pagination cursors, transport
limits, headers and credentials are excluded. Omitted oversized arguments are
identified; the full provenance remains in the source snapshot. Existing
resource parent links connect PDF/OCR/chunk representations to captured original
URLs without fetching them again. Missing ancestry remains unknown.
Both persistent plan backends preserve resource request provenance and parent
lineage across resume; Cozo also preserves the full dataset request provenance.

Snapshot V4 includes the existing resource provider/operation/request metadata
for research sources, so it survives export and readback. V1–V3 retain their
original canonical forms and fingerprints. Markdown renderer versions 1 and 2
also retain their earlier output when verifying published resources.

The populated smoke also checks that the model context contains paired `S`/`E`
handles and requires both fixture evidence records to be cited with their
corresponding host handles (`E1`/`S1` and `E2`/`S3` in the current fixture
ordering), alongside the shared date in the exported report. Handle names are
assigned by the host; the smoke assertions pin them only for these fixtures.
This validates the acquisition-to-citation seam, not external factual accuracy.
Web search results alone are discovery candidates and do not close research
gaps or become supporting evidence before a source is read. Contradiction
behavior is covered by the model-free snapshot/report tests.

Validation on 2026-10-16 with Qwen2.5-1.5B-Instruct Q4_K_M on the NVIDIA
GeForce 920MX passed both report scenarios: the empty-source run returned an
incomplete-coverage completion without a free-form second report; the populated
run produced `20 July 1969` with both evidence/source pairs, then the separate
MCP `resources/read` process retrieved the persisted report JSON and Markdown
with the date and bibliography intact. Full traces are retained under
`$HOME/llama-agent-smokes/report-composition-*` on the test host.

Repository and web workflows currently use the common route compiler and
execution envelope, with ordinary planning for request-specific paths.
Dataset and document continuation remain compatibility bridges while their
request-specific inventory/materialization facts are moved into graph
definitions; the execution envelope and generic graph runner are already
shared with OpenAlex.

## Next adapter seams

When adding another domain, put reusable method structure in the workflow
graph. Add a small domain validator only where the host must establish an
inventory, materialize a typed resource, or verify a domain invariant. The
common route compiler validates capability/context requirements, resolves the
tool view, and produces the envelope; it never gains a domain branch. Tool
execution remains host-validated regardless of how a candidate path was
proposed.

## Flexible investigation methods and model formats (2026-10-25)

Verification status: the earlier 19-test run was followed by a Vulkan/Cozo
build of baseline `4d5e3114a` and eleven passing focused CTests. Its physical-GPU
Qwen/Nomic workflow smoke failed: it selected customers instead of orders,
omitted the requested amount column and returned unsupported measures after a
negative review. The host verification/repair changes now described in
[Host verification and bounded repair](agent-host-verification-and-repair.md)
have deliberately not been compiled or tested. Earlier passing results do not
verify this change; model, daemon and browser verification remain outstanding.

Compact DSL remains the default request/model profile. Route, blueprint, plan,
workflow and workflow-candidate selectors now use local `selection.*` flat DSL
contracts when DSL is selected. These headers are control contracts, not newly
registered tools. The family selector and its bounded repair also retain DSL.
Explicit JSON mode retains JSON responses. Tool schemas, canonical arguments,
workflow packages and persistent plan records remain JSON internally; structured
source data is not an instruction to change the model's output format.

A blueprint can exist without an executable workflow. With `preferred` policy
and no materializable workflow, the production route defers to the existing
model planner inside the same authorized envelope. The host supplies the original
method outline, goal and criteria, then persists the concrete task with its
blueprint provenance and hard constraints. This does not publish a reusable
workflow definition. `required` policy continues to reject a missing workflow.
Production selection disables lexical blueprint fallback; the legacy C++ opt-in
remains available only for explicit compatibility callers.

A bound workflow graph is the executable method. Its blueprint binding can
include `phase_bindings`, mapping each original step ID to declared transition
IDs. Package import and route compilation validate those references. A
`blueprint_outline` observation retains original identities, intent and
`depends_on` links; its confidence is zero because method provenance is not
execution evidence. Concrete transitions use the linked phase's title and intent.
The phase mappings survive both SQLite and Cozo plan serialization.

`model_supplies_arguments` now applies to later tool transitions as well as entry
transitions. An optional host callback fills remaining arguments using the same
DSL/native action generator. Fixed templates and structured bindings remain
protected. Deterministic transitions validate and execute without model generation.
The normal runtime persists the resulting step before execution and retains the
same cancellation, repair, continuation-budget and evidence gates.

`optional_availability` allows a branch to disappear when its tool capability is
unavailable. It is distinct from `optional`: a chosen acquisition step can remain
mandatory even if its capability was optional for the method as a whole. Choices
are projected against the authorized tool view and declared source prerequisites.
Numeric zero, false and an empty result array are present data, not missing fields;
they do not establish evidence sufficiency by themselves.

Later investigation calls derive their CAS baseline only from the initial binding
and successful completed case observations. A successful publication may advance
that baseline. A read showing a different external revision stops the workflow
instead of silently rebasing it. Truncated observations do not establish a new
case baseline or complete source-kind inventory.

The new deterministic checks are registered as
`test-agent-flexible-workflow-{formats,dataset-handles,continuation,blueprint,package}` and
`test-agent-planner-blueprint`; they use explicit checks with `NDEBUG` enabled.
Existing adapter, Cozo publication, bootstrap and routing contracts are extended.
The follow-up dataset contracts are authored, not reported as passed.

### Scoped dataset and column contracts

Planner and workflow-action reference resolution share
`common_agent_resolve_dataset_inventory_reference` in the independent dataset
contract library. Both compact `dN` handles and legacy indexed references resolve
against the same host snapshot, including consistent overflow and stale-index
errors. Resolving a handle never authorizes storage access.

Dataset-aware schema projection belongs to the existing tooling model-projection
module, keeping the dataset contract library independent of the tooling library.
The statistics model contracts declare `x-agent-column-of: dataset` on column and
grouping fields. The projection reuses the existing enum-intersection helper to
constrain both DSL grammar and explicit JSON schemas to known source columns.
With several unbound datasets it uses their column union only when all schemas
are known; final validation checks membership in the dataset actually selected.
A bound dataset narrows the choices to its own schema. Unknown schemas are not
treated as complete, and existing registered enums are never broadened.

These constraints use schema data, not user-message keywords or a list of banned
statistics names. A real column named `null_count`, `null` or `none` remains valid;
quoted column names are not silently removed. Whether grouping is appropriate
to the task remains a model decision, rather than a host guess from wording.

Action selection presents the complete candidate inventory, with quoted metadata
and per-dataset columns for argument generation. It relies on the existing final
token admission to reject oversized mandatory context instead of advertising
handles whose descriptors were cut off. Examples are filtered against the final
projected schema. An explicitly empty example list suppresses the compact
renderer's illustrative fallback, preventing stale aliases from reappearing.
Repair receives the rejected action as quoted data and the actual validation
error; it does not assert that any unvalidated selection has been approved.

### Declared result assurance and bounded repair

The starter dataset analysis/quality workflows now use revision v3. Optional
`verification_checks[].tool` selects a registered operation without forcing a
one-action workflow into a fixed transition graph. `declared_claim_tools`
enables bounded numeric evidence handles only for the relevant operation.
Existing v2 definitions remain readable. Reimport the starter package to select
the new declarations; the running library is not changed by editing this file.

Ordinary DSL reflection can request a response revision or additional evidence
through existing assurance actions. A rejected draft cannot become accepted
because the review counter expired. No review or execution budget defaults are
increased. See the linked implementation note for exact lifecycle semantics,
source locations and the authored, currently unrun verification cases.


### Evidence review after a terminal workflow state

A terminal graph state may declare one fixed `model_choice` transition with
`review_only: true`. Normal graph traversal ignores this transition. The host
may invoke it for a negative answer review while the task plan is still active.
Accepted completed plans remain closed. The reachable review subgraph uses
available, authorized reads by default. A tool transition may explicitly declare
`review_mutation_allowed: true` to repair unfinished work within the existing
route. This host-owned opt-in is retained by package, SQLite and Cozo codecs;
it does not grant tool permissions or bypass policy, schema, revision or budget
checks. Each generated mutation must match its exact declared transition and tool.
Artifact composition remains excluded from this review mechanism. Subsequent choices retain the unresolved review
checklist from the existing `response_review` observation, including after resume.

`assurance_action: revise_plan` with a descriptive `next_action` delegates that
text as repair guidance. It does not count as an executable repair by itself.
The existing execution, tool, plan revision and storage budgets govern admitted
work. An answer-review round is refunded only after executable repair is admitted;
a fresh verdict is still required after the additional evidence.

The investigation package v10 uses this entry for additional resource ranges,
retained relations and event pages. Empty case lists have an explicit choice
between source discovery for a new investigation and clarification. The existing
case path is available only when the observed list contains a case identity.

### Resource IO and model-visible text

A bounded `resource.read` result is retained intact up to the existing durable
result ceiling. Prompt rendering may show a shorter UTF-8 prefix. The projection
then carries two different ranges: `source_read_range` describes the tool's IO,
while `model_content_range` describes exactly the bytes shown in that projection.
`returned_content_complete: false` requires a read from its `next_offset` when the
remaining text is needed, even if the earlier tool call exhausted the resource.
This projection changes no stored content, resource identity, or source position.
An observation omitted entirely by the prompt budget is not inspected evidence.

Investigation graph responses identify their coverage as a selected neighborhood.
Case-wide relation counts must not be treated as the expected size of a centered
expansion; additional inspection depends on the task and review need.


Deferred plan arguments and bounded recovery
-------------------------------------------

A model may reference an earlier step with `$alias.field`, including integer,
boolean and structured inputs. The planner preserves a deferred binding rather
than inventing a concrete value. Parsing checks the producer and adds a dependency;
execution resolves the observed output and validates its actual type and bounds
against the registered tool contract. Argument-repair JSON uses the same public
reference syntax. Internal binding objects are not the model-facing repair format.

Tools can declare `x-agent-pagination` in their model input schema, with `cursor`,
`next_cursor` and `identity_fields`. Workflow argument selection validates a supplied
cursor against successful observations of the same tool and query identity. The
first page omits the cursor. A rejected token gets one bounded argument-selection
repair; it does not silently restart acquisition or change the query.

An omitted review blocker remains unresolved. Acceptance requires explicit
resolution of every retained blocker. Argument validation failures may be repaired
by replacing the failed step with a corrected call; unchanged retry eligibility
remains governed by the host continuation policy. Investigation repairs reuse the
verified case baseline and host argument bindings, including revision fields.

### Argument budgets and bounded progress recovery

Operation-name selection and argument generation use separate output budgets.
Workflow argument demand follows the selected contract, bounded by
`planner_n_predict` (or the general generation limit when unset) and the existing
context allocator. Without a configured limit, the bounded fallback ceiling is
2048 tokens. Remote token estimates remain conservative estimates. One
regeneration can use the remaining configured output allowance after truncation;
schema repair uses the same two-attempt bound for JSON and DSL. A remote
`finish_reason=length` on a structured response is reported as output truncation
before schema validation and is never executed as a complete action.

A host tool may opt into no-progress recovery with input-schema metadata
`"x-agent-progress": {"changed": "/scope_changed"}`. The JSON pointer addresses
a boolean in the successful result payload. Only an explicit `false` in an
untruncated successful observation blocks an identical call. Execution arguments
come from the saved `workflow_arguments` record when present; revision and other
identity fields participate in the comparison. A different value or revision
remains eligible. This guard is not inferred from prose or from ordinary repeated
reads, and it uses retained plan observations after resume.

When such an action follows a model choice, the host reconsiders that choice once
with the no-progress observation and remaining declared choices. It never marks
pending work complete or activates a final answer on this basis. Recent bounded
completed results accompany refreshed observations so the model can recognize
already satisfied changes. Investigation workflows consult the current case
scope before requesting another scope update.

Empty results used internally to continue a bounded slice remain valid. If the
outer runtime ultimately stops at its budget without a verified answer, it
returns an explicit incomplete status with the saved plan and progress, retaining
its continuation checkpoint. The web client must not receive a successful empty
answer for that outcome.

### Model arguments and canonical workflow calls

Workflow entry, continuation and reflection use the same resource normalization
as ordinary runtime calls. The model-facing `resource.read` and
`resource.inspect` contracts use `id`; the execution contracts use `uri`.
An already-bound URI removes the model's identity requirement, while optional
read position and size remain available. The host never asks the model to
repair a field introduced only by workflow dataflow.

Model-owned fields are checked against the projected contract separately from
the completed call. Resource handles and canonical references are resolved
before host-binding comparisons; equivalent references are accepted and
conflicting aliases or host bindings are rejected. The authorized tool view
validates the complete canonical call, retaining its execution schema and
authorization checks. Schema or model-reference correction has the existing
bounded retry; it cannot change a host-bound resource.
When only a model projection is available, a missing execution view is reported
as a host integration error before requesting resource arguments from the model.

Reflection can resolve a resource binding from a completed transition's retained
observation after a plan-store reopen. The resource URI remains host-owned,
while the model can request a bounded offset against that same resource. This
does not extend the execution budget or establish that a report was verified.

### Report scope repair

The investigation report-composition workflow v12 lets the model compare a
requested saved case window with current case scope before composing a report.
Its optional scope update preserves existing evidence, refreshes the current
case revision and returns to preparation. A negative answer review can select
the same preparation path to repair an omitted update or refresh a stale report.
Only the scope update and report composition transitions opt into review
mutations. Evidence reads remain available for genuine evidence gaps; they do
not substitute for an unfinished requested change. Existing continuation and
no-change guards still bound the work.

During review repair, an identical already-successful read in the active route
is reported as `workflow.no_progress`. The existing bounded choice reconsideration
can select another declared action. A changed byte offset, cursor or other
argument remains eligible. A completed mutation resets this read comparison;
ordinary reads outside review and reads in a new route segment are unaffected.
This guard does not claim that an external source can never change; an explicit
refresh is new work and must be represented by its authorized operation.

### Partial report review and bounded continuation

Report storage, evidence coverage, and review are independent facts. An
`investigate.report.compose` result reports `report_status: saved`,
`coverage_status: limited | no_recorded_gaps`, and `review_status: unreviewed`.
The legacy `complete` flag continues to describe recorded coverage gaps. It
never proves review acceptance or failure to save a report. A report update
using retained material can satisfy its task with explicitly qualified
coverage. Requested acquisition and unsupported conclusions remain blocking.

Reflection can return at most eight optional `parts` assessments. Each identifies
an issued `observation_id`, an exact `excerpt` (at most 512 bytes), a `status`
(`reviewed`, `requires_work`, or `unreviewed`), a `reason`, and supporting
`evidence_ids`. DSL uses a `part observation_id="e1" excerpt="..." status="reviewed"
reason="..." evidence_ids=["e2"]` line. The host requires a completed successful
resource content read, matches the literal excerpt, validates evidence references,
and supplies the resource URI and content fingerprint itself. This is a model
assessment of that excerpt, not factual certification, approval of unseen text,
or proof of exhaustive coverage. Blocking defects still belong in `issues`;
optional future work and accurately disclosed limitations belong in advisory
notes. No excerpt verdict clears an unresolved blocker.

The existing review checklist and plan observation journal retain these
assessments with draft and evidence fingerprints. Omitted assessments are reused
only while the exact resource read and its supporting evidence still match their
host fingerprints. A chat wording change alone does not invalidate an unchanged
report excerpt; changed resource content or supporting records require reassessment.
The response exposes `review_progress` (`review-progress.v1`) with `accepted`,
`paused`, `parts`, `remaining`, and `follow_up`. Acceptance refers to the requested
outcome; quoted parts remain independently scoped. The web client presents these
alongside the saved revision and preserves the metadata across history reloads.
Private display records use the existing conversation resource store and are
excluded from model-visible accepted conversation history.

A budget stop preserves `ok: false` and the unapproved draft while presenting a
paused review in the UI, with a user-selected continuation action. It does not
approve an answer or discard outstanding mandatory operations. Capacity
preflight uses the actual plan policy, and insufficient durable step capacity is
reported as a limit instead of a generic execution failure.

On a later turn, the ordinary model plan selector may choose a compatible
unfinished review, including an exhausted or execution-completed plan in the
same namespace, project and chat. The host creates a new route/plan where needed,
retaining a version-bound `prior_work_checkpoint` observation referencing the
source plan, its bounded context, evidence fingerprint and last review. The
source journal remains unchanged. Current tool authorization and route selection
apply afresh; old steps are not copied or marked executed. Reads and any further
mutations must pass the current contracts. Earlier reports remain immutable.
Once linked successor work exists, automatic selection offers that work rather
than repeatedly offering its parent. This mechanism does not automatically
continue after a budget stop: a new user turn supplies the next bounded run.

Prepared regression coverage is in `test-agent-synthesis-state`,
`test-reflection-json`, `test-agent-context-management`,
`test-agent-continuation-control`, and the continuation group of
`test-agent-flexible-workflow`. Web session contracts cover a terminal SSE
failure followed by paused HTTP progress and history restoration. These checks
must be built/run separately; the presence of the contract does not establish
that Luna makes the intended review decisions. The model scenario is: update a
saved case window and report, retain disclosed coverage gaps, verify that the
update is recognized, then exhaust a bounded review and explicitly continue it
in a later user turn without repeating the saved scope mutation.

### Reflection follow-up text and blocked outcomes

The reflection `next_action` field describes one unfinished work need and permits
up to 1024 Unicode code points in both the native schema and the JSON/DSL parser.
The shared context allocator and configured generation limit still bound the
complete request. `revision_guidance` carries detailed corrections; `issues`
carries blocking defects. Avoid repeating that information in `next_action`.
Nonempty legacy `next_action` text retains its `set_next_action` operation;
acceptance with unresolved operations still requires clarification.

When a failed mandatory operation has no supported recovery, a native review can
return `decision: revise`, `assurance_action: fail_bounded`, and
`task_outcome: blocked`, with the reason in `revision_guidance` or `issues`.
It does not need a retry or replacement. `fail_bounded` cannot also mutate or
execute plan steps. A review requesting actual repair still requires a supported
corrected call or eligible retry. Existing host-bound argument-repair contracts
remain dedicated correction requests. DSL restricted failure review retains its
existing `reflect abort` stop alternative.

The runtime retains the blocked verdict and correction guidance in the existing
review journal, includes the reason in the failed result, and preserves failed
mandatory work. A model-declared blocked result is an execution failure, rather
than an invented host budget pause. It never becomes an accepted report or a
completed tool operation. When regeneration also fails, diagnostics retain the
bounded validation errors from both attempts so a later schema error cannot
hide the first semantic rejection.


Blocked collection and review outcomes use the existing validation and review contracts:

- `investigate.collect.identifier_field` is linked to its `dataset` by
  `x-agent-column-of`. Model projection exposes known logical columns, and the
  collection adapter validates membership before querying the source. Invalid
  fields are argument validation failures and use the existing bounded argument
  repair path. No identity-field alias is inferred by the host.
- A `fail_bounded` response cannot schedule work or complete unfinished steps.
  An already completed host step may be repeated in legacy completion
  bookkeeping; the host removes that redundant operation before execution.
  Native failure-review schemas separate stopped and continuing responses.
  Their root declares an object and preserves complete alternatives for local
  grammar generation. HTTP inference transports non-tool root alternatives in
  its existing `value` envelope, validates the complete selected alternative,
  and unwraps the result before reflection parsing. Non-strict provider output
  still requires local validation; a stopped response cannot also schedule work.
- A validated stop carries optional `review_progress.blocked_reason` through the
  existing result, JSONL and display-only history record. It remains `ok: false`,
  `accepted: false` and `paused: false`. The UI shows unfinished blocked work
  without treating it as an infrastructure failure or accepted report. Invalid
  model responses still use the ordinary error path.
- A validated blocked outcome is retained in conversation context as an
  explicitly unfinished host review, with a reference to its plan when one
  exists. A later turn may choose a new plan or resume prior work with that
  context; a retry of the same request excludes its own earlier outcome and
  may save an ordinary successful response. The assessment remains untrusted
  context and does not manufacture a completed operation or resource identity.
- Entry-tool selection presents the active workflow's entry instructions next
  to each corresponding authorized candidate before generating arguments.
  Selecting an existing record still requires an established record identity;
  the model may choose discovery or creation when the workflow allows it.

These contracts do not require a time interval or a particular entity type.
The model selects an appropriate column from the configured source schema.

### Project context across development phases

Starter v52 integrates `context.resolve` into the existing code orientation,
evidence analysis, diagnosis and phase handoff procedures. Context resolution is
optional and model-directed. It reuses the graph projection and explicitly selected
source reads; it does not create a workflow or initiate a thinking-mode change.
Deliberate identifies material gaps, and existing research escalation investigates
them before returning observations to the same outer plan. Adequate evidence is
reused across phases and resume; a changed source, focus or unresolved coverage
can justify a new read. Durable knowledge still uses the existing authorized
comprehension-refresh procedure. See [project context](context-graph.md#project-context-in-development-workflows)
for the contract and source authorization limits.

When a change-impact brief would crowd out other evidence, the model can request
`output_format: "compact_dsl"` and inspect its retained resources as needed. This
uses the shared flat DSL renderer and the existing plan-observation lane. Indexing
status is evidence: missing relations during active/unknown coverage can justify
source search or a later bounded query, never an unbounded host retry loop or a
claim that no callers exist. No new workflow phase is required.


### Workflow call validation

`return_state` is valid only on a `returns_to_caller` link and must name a
terminal state or a state with an outgoing transition in the caller definition.
The host saves it in the call frame and emits it with the returned child segment.
State replay starts at that return point and applies subsequent caller steps.
The model does not reconstruct the stack or copy references to return.

The isolated `scripts/agent-workflow-call-luna-smoke.py` fixture creates a failed
CMake test, retains its receipt, then selects the diagnosis graph explicitly.
It requires the local Luna environment, Cozo and the configured Podman debug
image. Its result is model evidence only when the retained trace confirms the
call and return; a successful answer alone does not establish that path.

Called workflow requests include a host-owned completion-scope note derived from
the durable call stack. Child review evaluates child observations and cleanup;
returning and caller synthesis are subsequent host work, not missing child
evidence. Free-method phases still require an explicit graph binding; a stack
frame alone does not turn an arbitrary method phase into a graph call site.

Tool result storage and model views are described in [Tool result retention](tool-result-retention.md).

The production execution allowance has a floor of eight iterations, independent
of the default reflection count; higher configured review/revision requirements
remain honored. Explicit per-request execution limits remain authoritative.
Linked workflows receive authorized observed rows for materialized outputs of
at most five rows, within a 4096-byte context bound. Larger outputs are not read
for this preview. Dataset analysis v5 exposes schema and sample inspection so
models can establish actual fields before constructing column-dependent queries.

Plan storage defaults to 20 steps. The dependency depth limit is also 20.
Linked workflow admission checks the entire
materialized chain against remaining capacity before publishing a route change.
When capacity is insufficient and continuation budget remains, the existing
prior-work successor mechanism retains the pending workflow identity and entry
arguments alongside source-plan evidence; execution budgets are carried forward.

Host-owned workflow proof sources retain their separate control-observation
budget across graph and generic workflow handoffs. Admission accounts for the
new chain's tool observations and control proofs as well as steps. Limit errors
identify evidence, workflow-control or resource-chunk capacity. Already resolved
dataset identities can enter the dataset planner after selection; known schemas
are reused, and repeated-read feedback directs the model to retained evidence.
