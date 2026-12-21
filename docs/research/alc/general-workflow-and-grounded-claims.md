# General workflow checks and source-bound declared claims

This extends the [saved workflow evidence join](live-evidence-analysis.md). It
reuses the existing workflow evaluator, claim parser, source-handle verifier,
resource publisher, positive-source importer and frozen-reference qualifier.
Numerical ALC primitives, original weights and production activation are unchanged.

## General workflow conditions

The existing evaluator supports required fields, equality, membership, counts,
status, dimension membership and coverage. Collection can now materialize a bounded
replay snapshot while evaluating those same conditions. The ordinary verification
API still returns the same records; enabling learning does not rewrite a workflow
or invent an expected value from the candidate response.

At the successful saved-slice boundary, before workflow return/handoff, the live
producer resolves the declared checks using the existing scoped data reader. Their
recomputed fingerprints must match the latest passed host records. Missing,
changed, unknown or over-budget evidence does not produce an approved source.
This may perform additional bounded reads while collection is enabled; it is not
an inference speed optimization. The existing reader authorizes lineage and bounds
rows; unavailable or changed inputs cause abstention.

Snapshots distinguish dynamic arguments/results from fixed literal, observation,
handoff and earlier-transition dependencies. Dataset-row dependencies retain both
the original reference and its resolved rows. Background replay never fetches a
new dataset: changing a bound reference is UNKNOWN. Stable operation names avoid
reinterpreting old records through enum ordinal changes.

Native replay calls the same evaluator. Result-dependent checks apply only with
matching original execution evidence. A changed scan option is not automatically
classified as a worse result; the old result simply cannot establish it. Existing
result-profile normalization, including implicit empty grouping, is preserved.
Optional or constant-only checks cannot replace a required behavioral contract.
All required applicable checks must have complete snapshots.

## Source-bound answers

The normal grounded compact-DSL draft path now records the exact pre-generation
request, returned raw draft and host source handles, before runtime separates
answer prose from its declared claims. JSON-output turns are not relabeled as DSL.
The producer requires EOG completion, the same accepted response text, an
unambiguous draft, the latest matching host claim proof, and all required
before-answer workflow checks. A rejected or superseded draft cannot borrow the
accepted answer's receipt.

The existing claim verifier checks handle identity, value, unit, dimensions,
status, source position and source fingerprint. The native contract preserves the
original checked fact set, so a shorter answer cannot silently drop required
facts. Equivalent wording remains possible. **Free prose is not semantically
verified by this contract.** Matching structured claims does not establish that
all surrounding text is true or that the whole user goal was satisfied.

The recorded context has `response_contract=grounded_draft_dsl`, original messages
and grammar, and no fabricated tool schema or appended assistant action. It is a
free-generation context, distinct from SemiOracle's forced contexts. Up to four
answer snapshots and 4 MiB of serialized payload are retained per request. Existing
global collection and tool-use family policies also govern their source operations.

## Shared publication and task identity

Both routes use `flydelta_verified_execution` and the existing positive-only
qualification path. Publication is shared, with explicit verification scopes
`declared_workflow_checks` and `declared_source_claims`. There is no new learner,
resource store, external service, semantic router or source-specific training math.
Original model identity is not guessed; fresh reference execution binds the model.

New automatic views of one original request share task identity and workflow
family. They cannot count as independent cases or cross train/evaluation
partitions. The existing study builder currently deduplicates such views; this
change does not introduce multi-view training or multiply readiness counts.
Historical records retain their original producer metadata.

## Recorded grammar in deterministic completion

Native functional completion previously used unconditional greedy selection even
when a recorded context contained output grammar. It now uses the established
llama grammar sampler before greedy selection, with a fresh grammar state for each
original/identity/candidate completion. Grammar constrains decoding, not weights.
The logit metrics and reference-forced trajectory keep their existing definitions.
This does not restore original production sampling state or KV history.
Responses explicitly report whether recorded grammar was applied; qualification
and cache revalidation require that flag when the input contains grammar.

Results for grammar-bearing contexts must not be presented as learning gains over
older unconstrained completion runs. Binary, library, source and input bindings
invalidate incompatible caches. Grammar-free completion remains greedy. Correct
facts supplied by a source handle or constrained by grammar are not evidence of
newly learned knowledge.

## Unknown and unfinished evidence

A supported contract is not the same as a conclusive observation. Unknown checker
results and missing applicability of original result evidence remain UNKNOWN in
the native adapter. Incomplete generations remain pending. A real failure of a
required condition can be conclusive without making every other condition known.
Neither UNKNOWN nor host approval alone admits training.

See the [implementation checks](results/2026-12-21-general-workflow-and-claims.md)
for positive/negative fixtures, actual model output and the remaining limits.
