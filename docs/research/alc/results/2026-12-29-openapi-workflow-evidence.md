# OpenAPI workflow evidence and dataset handoff

## Scope

This verifies the ordinary agent workflow and learning-observation producer
path. It is not an ALC training, generalization, or acceleration experiment.
The original model weights remain unchanged.

OpenAlex rules remain in the starter workflow package and provider declaration.
Host changes concern generic argument projection, error reporting, workflow
identity, dataset bindings, compact DSL, and numerical evidence presentation.

## Corrections

- Failed HTTP operations retain a bounded, UTF-8-safe API explanation with the
  failed arguments. Repair reuses the existing contract and grammar path.
- Workflow transitions can expose selected model argument fields while retaining
  the complete host execution schema and fixed arguments.
- Removing fixed fields can make formerly exclusive schema alternatives
  overlap. The projected partial-call schema permits those completions; the
  original merged-call schema still enforces source exclusivity.
- Search-method selection distinguishes concrete requested filter values from
  requests to group records by a field. The lexical prerequisite is declared in
  the workflow rather than hard-coded in the host.
- Materialized dataset identity survives workflow handoff, including a terminal
  model-choice envelope referring to the acquisition.
- The selected operation precedes source-only bindings when constructing the
  existing dataset A* proposal.
- Terminal continuation links resolve against the validated terminal choice,
  rather than only the last tool transition.
- Model-facing aggregation requires measures. Primitive compact-DSL directives
  use typed positional or named slots rather than unrestricted call-like text.
- A generic grouped-count method selects a real schema column and constructs
  the row-count operation in the host.
- OpenAlex explicitly selects the remaining method after acquisition. Generic
  analysis, grouped counts, quality, joins, full text and discovery completion
  remain separate declared outcomes. A selected method has a required link;
  the model is not asked to opt out after already choosing the method.
- Eurostat's further-analysis links are optional after verified retrieval and
  materialization. A retrieval-and-inspection request need not manufacture a
  second query. Required metadata, dimension, status and numeric-evidence checks
  remain in place.
- Optional continuation selection uses the same bounded numerical evidence
  projection as final synthesis. Previously its prompt contained only a
  one-row/nine-column receipt; the actual Sweden/2020 value was shown only
  after another analysis had already been chosen.
- Compact optional continuation selection declares completion explicitly. A
  complete answer omits a continuation identifier; incomplete work requires a
  permitted identifier. The host rejects conflicting decisions and does not
  expose completion for mandatory continuation catalogs. This addresses an
  observed answer saying the request was fulfilled while selecting a join.
- Continuation freshness depends on source evidence, workflow arguments and
  handoffs, rather than derived verification receipts. The numeric-claim receipt
  previously reopened a completed Eurostat workflow after a correct response.
  Receipts remain in synthesis/review evidence; changing source observations or
  arguments still invalidates the continuation decision.
- Catalogue search and reformulation expose only `where` through the existing
  model-field projection. The starter package is v84 and the Eurostat metadata
  workflow is v14; fixed projections and bounds remain host-owned. This limits
  the method contract but does not prove the generated filter is semantically
  correct.
- Concrete record and column selection retains the current result and its
  candidate attributes. Historical action context remains on workflow action
  choices rather than being repeated on those record-matching decisions.
- Aggregation participates in existing numeric grounding. Compact synthesis
  supplies qualitative prose; named result records and source identity are
  rendered from host evidence and pass through the existing claim verifier.
- The shared result-context mapper handles both positional rows with headers
  and already named row objects. Group keys and counts remain in the same
  public record; scan and row-count receipt metadata are not emitted as findings.

## Verification environment

Final follow-up verification continued on 2026-12-30.

- Model: Qwen2.5 1.5B Q4_K_M, GPU execution with automatic fitting.
- Context: 8,192 tokens; tracing and generation tracing enabled.
- OpenAlex: existing OpenAPI provider, bounded five-record page, projection
  `id,display_name,publication_year`.
- The persistent Cozo store retains older, identically named OpenAlex imports.
  A fresh store would mask the source-selection regression.
- Live checks use daemon `run_turn`, imported workflow definitions, registered
  tools, the ordinary continuation resolver and learning ingress.

Eleven focused CTest cases passed after the final host change: plan storage,
reflection JSON, compact DSL grammar, workflow grounding, the tool catalog, and
the five flexible workflow groups, and synthesis-state regression coverage.
The latter checks that verification receipts retain review visibility without
reopening completed work, while changed arguments and source evidence do
invalidate completion.
The OpenAPI provider executable also passed separately, including its bounded
error and provider-contract assertions.

## Live verification

| Case | Result | Evidence |
| --- | --- | --- |
| Topic search followed by grouping | Passed | `search: "machine learning"`; the acquired dataset remains bound through schema selection and `count(*)`; `publication_year=2015, count=2` and `publication_year=2021, count=3` appear together in the final answer. |
| Topic plus publication-year filter | Not accepted | The model supplied only `filter: publication_year:2021`, losing the topic, and chose `id` instead of `publication_year` as the grouping column. Valid tool execution does not repair that semantic mismatch. |
| Discovery without analysis | Not accepted | The model changed the phrase to `machine_learning` and chose `fulltext` despite the request for titles and years only. No full-text call ran because the configured provider did not expose a compatible target. The returned records are a different query result set. |
| Eurostat regression | Not accepted | A correct Sweden/2020 value of 25.2 passed metadata and numeric checks but was rejected by stale completion bookkeeping. After that host correction, new full runs failed earlier during catalogue argument generation; end-to-end success after the correction is not established. |

The Eurostat runs distinguish three separate failures:

- `eurostat-explicit-completion-regression`: the model explicitly completed the
  verified retrieval, drafted Sweden's 2020 population density as 25.2 persons
  per square kilometre, and received a supported reflection with no blocking
  issues. Appending the numeric verification receipt changed the continuation
  fingerprint and reopened mandatory work. The host therefore rejected the
  otherwise supported draft. The regression test now covers this bookkeeping
  sequence and preserves invalidation for changed source evidence or arguments.
- `eurostat-stable-evidence-regression`: after the host correction, the model
  omitted the catalogue predicate and emitted sorting plus `distinct` instead.
  The broad result contained 64 identifiers; candidate selection refused the
  existing maximum of 32. The continuation fix was not reached by this run.
- `eurostat-filtered-evidence-regression`: after limiting the catalogue method's
  model fields to `where`, the model generated repetitive incorrect predicates,
  including dataset identities as column names, and reached the output limit.
  The real turn failed during linked workflow argument selection. No successful
  retrieval or final answer is claimed for this run.

The traced argument prompt still includes the full available-dataset inventory,
including unrelated older imports, even when the source is host-bound. The
incorrect response copied inventory identities and types into predicate slots.
This identifies unnecessary context in the argument-generation seam; it does
not establish that removing it alone would fix model behavior. No inventory
clearing, larger budgets, or task-specific host routing were used to turn these
failures into a passing result.

For the filtered case, the requested operation was a topical query with both
`search: "machine learning"` and `filter: publication_year:2021`, followed by
grouping on `publication_year`. Instead, the API returned a broad 2021 page
including PRISMA reporting guidelines and global cancer statistics. The model's
reflection accepted the response. This is a negative observation about semantic
argument/column choice and its review, rather than a failure of the native
row-count arithmetic.

Standalone method discovery was checked through the real package installer and
route compiler on a dataset-only host: grouped counts, analysis and quality are
offered without an OpenAPI provider; the dedicated join blueprint appears only
with the multiple-dataset prerequisite. Removing aggregation capability removes
the grouped-count route while preserving the join route. This is a catalog and
admission test, not a new model-backed join execution proof.
The package also declares the shared grouped-count target in existing web
research, literature/entity search and Eurostat dataset handoffs. This avoids
limiting discoverability to a new task's initial catalog.

## Negative observations and limits

Earlier executions completed their scheduled plans while failing the requested
analysis. A completed turn is not the semantic acceptance criterion.

Observed failures included selecting an older dataset, selecting schema
inspection instead of the chosen aggregation, omitting `group_by`, treating a
terminal method choice as completion without running its continuation, and
omitting or inventing counts in prose. These motivated the corrections above.
Replacing spaces in a search phrase with underscores also produced a different
live OpenAlex result set. The declared search method now explicitly preserves
natural-language phrase spacing.

A separate direct-entry test supplied a literal dataset URI while many
identically named datasets were available. The small model selected a different
allowed dataset handle. The grouped-count operation itself executed, but that
test is not accepted as correct source selection. Acquisition-bound handoff and
free model source selection must not be conflated.

The generic broad analysis path also accepted a row-count measure with an
irrelevant column token and an arbitrary output alias. The declared grouped
count method avoids generating those arguments by using the existing
`count(*)` contract. This is not evidence that arbitrary model-selected
aggregation arguments are semantically correct.

No successful tool-repair learning pair or parameter update is established by
an ordinary successful discovery run. Collection, qualification, training and
activation remain distinct stages.

## Comparison with the last correctly grounded retrieval

The correctly grounded `eurostat-explicit-completion-regression` run and the
subsequent failures do not have identical model inputs. Its first argument
prompt contained 15,557 characters and 17 dataset descriptors. The later
`eurostat-filtered-evidence-regression` contained 17,832 characters and 22
descriptors. New imports accumulated in the persistent store. The continuation
fingerprint correction cannot explain catalogue argument generation: it changes
completion bookkeeping after evidence acquisition, not the action prompt.
The later `where` field restriction prevented unrelated sort arguments but did
not remove irrelevant source-choice context, and did not restore retrieval.

Argument generation now retains the complete inventory when the projected tool
contract still permits dataset selection. Otherwise it shows only sources found
in the fixed bindings. Filtering preserves original dN/index identities and
column metadata. Source authorization, execution validation, method selection
and full reference execution are unchanged. This uses the existing inventory
renderer rather than another source selector.

The same original question, persistent store and budgets were used for
`eurostat-scoped-inventory-regression`. The first argument prompt decreased to
6,222 characters and one dataset descriptor. The first generated action was
`where: title = "population density"`; the model then chose the existing sample
and reformulation path. This restores the shape of the first action seen in the
correctly grounded run, but does not establish full task success.

During reformulation the model copied sample-row attributes into multiple AND
predicates, including a dataset URI as a column condition. A malformed
multiword field was rejected (`unsupported dataset condition operator: start`),
but the model's correction removed that immediate syntax problem while
retaining the excess predicates. Further catalogue searches returned no useful
candidates. This is a separate remaining failure in method adherence during
reformulation; the inventory reduction alone is insufficient.

All eleven focused CTest cases passed after the inventory change, including
source-filtered rendering without handle renumbering and argument generation
without unrelated dataset-selection context. A successful end-to-end rerun is
not claimed from these tests.

The full scoped-inventory run ended with `turn_failed`: the final reformulation
was rejected with `workflow transition retry-catalogue-search (data.query):
unsupported dataset condition operator: code`. No Sweden observation or
successful final response was produced in that run. The next correction must
address the catalogue reformulation's predicate shape and validation feedback,
rather than increasing budgets or reversing source bindings and completion
bookkeeping.

## Reusing discovered catalogue candidates

Package v85, Eurostat metadata workflow v15, adds a guarded `select` outcome
following catalogue inspection. Nonempty observed sample rows can now enter
`choose-dataflow`, the same candidate-backed choice used for query results.
Previously the inspection decision offered schema, sample, search-again and
stop, but no way to select an already returned candidate. This forced another
query even when sampling had returned the desired title and code.

This change is declarative. It adds no host routing or separate selector.
Suggestions remain discovery evidence; the selected code proceeds to the
existing SDMX structure and content-constraint chain and the ordinary required
retrieval verification. Missing or empty rows disable selection. Reformulation
and bounded completion remain available.

All eleven focused CTest cases passed. New coverage executes the real workflow
graph from a completed sample: selection reaches `getStructure` using the
observed code, an invented code is rejected, and empty rows cannot select a
candidate and can still terminate with the unresolved outcome.

The full model-backed `eurostat-sample-selection-regression` run used the same
original question, persistent store and budgets. It did not reach sampling:
after an empty exact-title query the model chose `search-again`, copied host
argument names into predicates, chose another search retry and reached the
output limit. The final result was `turn_failed` during
`retry-catalogue-search` argument selection (`status=completed, stop=limit`).
Consequently the new sample-to-candidate transition is verified by the real
graph regression, but has not been exercised successfully by this full model
run. No end-to-end success or learned repair pair is claimed. This remaining
pre-sampling reformulation failure is separate from the corrected missing
selection outcome after sampling.

## Luna comparison

The existing `luna` profile was found in the local web configuration. Its
`openai-luna` base uses the HTTP backend and model ID `gpt-6-luna`.
The comparison reused that provider declaration, the original question, compact
DSL, persistent stores and test budgets, with context held at 8,192 tokens
rather than the profile's usual 32,768. Credentials were supplied through the
existing environment mechanism and are not included here.

`eurostat-luna-sample-selection` reached the catalogue query, SDMX dataflow
structure, content constraint and their dataset materialization. No catalogue
sampling/reformulation was needed, so this run does not exercise the newly
added sample-to-candidate transition. In contrast with Qwen's recent failures,
the catalogue phase progressed to metadata inspection.

The prepared `eurostat.getData` arguments contained only `format`, `lang` and
`datasetCode`. Required pre-tool checks reported missing `/geo`, missing `/time`
and unknown metadata support. The host therefore did not execute the data
request and returned `Which geographic area should the statistics cover?`.
The original question already specified Sweden and 2020. Although the wire
result was `ok: true` / `turn_completed`, this is not an accepted answer to the
statistical question: no requested observation was retrieved. The later loss
of requested dimensions in argument completion/clarification remains distinct
from catalogue query generation and from the sampling transition.

## Dimension evidence correction

Inspection of the Luna HTTP request confirms that the original Sweden/2020
question remained in the argument prompt. The model was shown only the
materialization receipt for the content constraint (61 rows, 15 columns), not
the actual dimension values. The existing handoff row preview excluded outputs
above five rows. Luna omitted the optional code fields rather than guessing;
the subsequent required-field gate asked the user for already specified intent.

The handoff now uses the existing grounding reader to project observed codes
for declared `dimension_membership` checks. It resolves the dataset through the
check's handoff pointer and only reads the matching verified dataset reference.
Code groups retain constraint-region, region-inclusion and key-inclusion flags.
The 4,096-character projection is explicitly discovery context, never a proof
of allowed combinations. Overflow emits an omission notice instead of a partial
set presented as complete. The original membership and retrieval checks remain
unchanged; no country, year or model-specific routing is introduced.

Eleven focused CTest cases passed after the correction. New assertions cover
metadata above five rows, grouped flags, projection overflow, undeclared checks
and unavailable data readers.

The first corrected Luna run, `eurostat-luna-dimension-context`, supplied `geo:
SE` and `time: "2020"`. All six declared metadata/dimension/status checks and
the numeric claim check passed; the retrieved value was 25.2. The turn then
failed safely during reflection: Luna appended prose to `reflect supported`,
which is forbidden by the compact verdict grammar. The ordinary review text
now states the exact bare supported verdict and the two-line incorrect/missing
formats. Parser acceptance was not broadened.

A following run, `eurostat-luna-dimension-review`, exposed another generic
argument-completion issue. Luna could see dimension candidates but considered
its hidden host-bound dataset identifier missing. Its prose reply was rejected
with the legacy diagnostic `compact DSL call syntax requires parentheses`;
following that diagnostic produced an incompatible function-style call.
Argument prompts now name the fields already supplied by host bindings without
publishing their values, and parse-repair feedback specifies the flat action
format. Concrete validation diagnostics are retained; only the misleading
parentheses instruction is replaced. A scripted inference regression verifies
host-bound-field context and correction to a flat action. All eleven focused
CTest cases passed again after these changes.

`eurostat-luna-bound-input-context` stopped earlier, while selecting the
catalogue code: the model returned `selection.candidate` without the required
`open!` header. Candidate selection now allows one format-only regeneration
for that specific missing-header error. It uses the identical candidate schema
and enum, and does not relax parsing or retry semantic/out-of-catalog choices.
A regression verifies the bounded header correction. Eleven focused CTest
cases passed after this addition.

### Accepted Luna execution

`eurostat-luna-format-recovery` completed successfully with reflection enabled.
The model selected `tps00003` from the actual catalogue result, supplied `geo:
SE` and corrected the time scalar to `time: "2020"`. All six declared checks
passed: geography, period, metadata membership, returned dimensions, observation
status and returned-code membership. The declared numeric claim for 25.2 also
passed. The review returned exactly `reflect supported`.

The public answer identifies Sweden, 2020, annual population density and persons
per square kilometre, and reports 25.2. The host appends the verified named row,
including geo/time/unit and the actual dataset reference. This establishes one
accepted full execution with Luna under the comparison configuration, not
model-independent reliability or an ALC training result.

A remaining diagnostic is that the optional continuation decision selected
additional dataset analysis while saying the earlier catalogue/metadata chain
was not visible in its local context. The full answer and reflection still
completed correctly. This should not be confused with the corrected absence of
dimension codes in the data-retrieval argument prompt. Prior failed Luna runs
remain documented above rather than being replaced by the successful result.

## Continuation decision evidence

Optional continuation selection now receives the same bounded plan tool
observation projection already used by workflow choices, together with a
bounded summary of recorded workflow verification outcomes. The newest
outcome per step/check/phase is shown, including failed and unknown outcomes;
records for unknown steps are excluded. Results are labeled as checks at their
execution time and do not replace freshness or authorization gates. The
existing numeric result handles remain in the prompt.

The `eurostat-luna-continuation-evidence` run showed the catalogue and SDMX
operations, six recorded passing checks, and the Sweden/2020 numeric result in
the continuation prompt. The projection explicitly reported truncation. Luna
selected `complete: true`, explaining that the catalogue, metadata and
retrieval were established. This is one observed decision, not a guarantee of
repeatability. Twelve focused CTest cases passed, including latest check status
and missing-step coverage.

The same run did not complete successfully: subsequent answer review did not
see the materialized row and requested a read of already verified values; its
later repair response also violated the reflection DSL. The host failed safely.
This downstream review issue is distinct from continuation selection and the
run is not claimed as a successful end-to-end response.

## Result evidence in final review

The prior continuation-evidence run revealed that final review saw a
materialization receipt but not the row already used by the host numeric
claim path. Reflection now receives the same bounded host-issued numeric
result handles used for synthesis, including the observed row, source
position and a request-local evidence identity. This applies to generic
numeric result evidence rather than specific geography, period or unit fields.
The ordinary review also receives the existing bounded recorded-check
projection used by continuation selection. The checks are labeled with their
execution-time scope; they do not automatically accept an answer. Missing
readers produce no fabricated result rows. The context allocator includes
these items in mandatory review context and retains its capacity checks.

Thirteen focused CTest cases passed, including a real reflection-engine prompt
test of row values, source position and evidence-identity projection, a failed
reader case and workflow-check visibility. An older dataset-materialization
test was updated to reflect the existing `source_selected` behavior: an
already resolved source is used directly without a redundant dataset.select.

`eurostat-luna-review-grounded-row` showed the complete row in review, but
reflection then disputed metadata coverage and eventually failed its repair
format. After recorded-check history was also made available,
`eurostat-luna-review-row-checks` completed successfully: Luna chose
`complete: true`, its review prompt contained the named row and dimension
check, and it returned `reflect supported`. All six declared workflow checks
and the numeric claim check passed. The returned answer includes the 25.2
Sweden/2020 record and discloses that not every dimension and availability
detail was visible to the model. This is one accepted live execution, not a
claim that every possible review or model is reliable.
