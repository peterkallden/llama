# Live tool recovery and positive execution producers

Live capture now crosses the normal runtime path, rather than only the direct
source-publication API. It remains optional, request-owned observation with frozen
original weights. It creates no inference approximation or automatic approval.

## Runtime integration

The daemon supplies `learning_producer_factory` when the existing adaptation
capture and collection permissions are enabled. The runtime host constructs one
producer for that turn. Disabled collection clears the observer. Tool-use domain
and per-family policies still apply using the resolved view's host metadata.
A failed factory or observation is auxiliary and must not fail the user turn,
regenerate a response or mutate execution permissions.

`agent_generate_observed` observes the exact post-presentation request and returned
result. The ordinary chat tool loop and planner tool-argument generation call this
same seam. The provider tool-runtime adapter observes actual execution results;
asynchronous completions are associated through their issued operation identities.
The ordinary chat dispatcher has an optional equivalent execution callback.
No alternate tool execution runtime is introduced.

A live producer accepts completed EOG generations with a parsable compact-DSL call.
It checks that the actual executed tool and JSON arguments match that generated
call. Host normalization/fixed bindings that change the call, missing requests,
ambiguous duplicate calls and incomplete generations cannot silently become
teaching evidence. Original prepared messages, verification schemas and any GBNF
are preserved. The reference observer/continuation input supports that recorded
grammar; it is not dropped or replaced during qualification.

The snapshot preserves model-facing messages, tool contracts and grammar. It does
not reproduce the original sampling, backend or KV state. Background qualification
executes and binds a fresh frozen reference. Original model identity is explicitly
unknown at this generic turn seam; it is not copied from the global material index.

## Two different outputs

### Observed failure/recovery

Actual failed executions retain their generated context. A subsequent successful
execution of the same tool can link the earlier failed context in an observed
recovery record. These are execution observations, not proof that the original
user goal was solved. Network/policy/host failures are not reclassified as model
mistakes. The subtype and actual tool status remain explicit.

`flydelta_observed_recovery` resources retain context references, failure codes,
execution evidence references and subtype. Without independent host verification,
`host_approved` is false and qualification returns `host_verification_missing`.
A normal successful tool execution without a previous failure or a verifier is
not collected as a positive demonstration.

### Verified positive execution

A registered `agent_learning_behavior_verifier` receives the original turn,
exact generation request/result, executed call and actual execution result. It
must supply an independent verifier contract, evidence reference, explicit task
and family, source classification and producer partition. Model text, returned
JSON claiming approval, tool success and turn completion cannot create that host
receipt. Without an explicit verifier, recovery material remains pending unless the completed-plan workflow path supplies its existing bound checks.

The daemon exposes this as its typed `learning_behavior_verifier` host field;
application hosts register verifiers through that seam. There is no default
semantic verifier that guesses user intent or copies the generated answer into
an expected answer. Existing native qualification still independently rechecks
supported verifier contracts before training; unsupported kinds remain pending.

A known successful host verification emits `flydelta_verified_execution` with its
concrete verifier and full conditioned context. This is a separate positive-only
source type, not a falsely labeled user-taught concept or a manufactured
baseline/conditioned/control contrast. Any prior failure is diagnostic lineage.
No matched control is invented, and the existing full repair gate is unchanged.
The existing positive-state adapter learns the reference state in that recorded
context; this does not establish transfer of the correction to an ordinary
context without feedback.

## Existing workflow checks

The runtime driver now hands the saved slice, before workflow return/handoff, to the same request-owned
producer. Exact successful executions can be admitted through existing bound
result requirements and their before/after host checks, without registering a
new callback. The initial profile was `statistics.describe.v1`. The [general workflow and
source-claim extension](general-workflow-and-grounded-claims.md) now reuses all
existing declared check operations and the grounded draft path. Sources
record their narrower verification scope and model-task-interpretation origin.
See [the full evidence-path analysis](live-evidence-analysis.md) for admission,
replay and unsupported-source boundaries.

## Registered task contract adapter

The daemon also accepts `learning_contract_provider`. When an explicit
`learning_behavior_verifier` is absent, it composes this provider with
`daemon_flydelta_contract_verifier`. The provider receives only the original
turn, never generated output or execution results, and resolves an independent
host-owned contract. Namespace, session and nonempty turn identity must match;
a contract from another turn cannot approve the current one. These identities
scope evidence, not learners.

The initial adapter reuses the existing native FlyDelta dataset-operation oracle
and its `v1` semantic decision contract. The expected decision, task/family,
evidence reference, source class and partition come from host registration.
Unsupported revisions, absent expectations and missing registrations remain
unknown. Expected decisions are never extracted from the candidate response.
No external protocol field is added to accept approval claims from clients.

For example, the controlled integration task requests `sum(amount)` grouped by
`region`. Successful execution of `max(amount)` is a known contract failure;
successful execution of the independently specified sum is a pass. A pass records
a positive execution, still subject to fresh frozen-reference qualification.
This verifies the selected operation, not arbitrary business outcomes or the
correctness of a later natural-language answer.

## Reuse and bounds

Both resource purposes use the existing resource store, catalogue, immutable
importer, qualifier and shared ALC pool. The importer knows the new types;
verified positive executions enter the existing positive route only after bound
native qualification. Observation records remain pending. Namespaces remain
provenance and do not create learners or determine train/evaluation partitions.

The producer bounds pending generations to eight and 8 MiB of serialized payload.
Up to eight successful execution snapshots and another 8 MiB of serialized payload
may wait for completed-plan verification. It bounds events to
32 and persisted material to 16 MiB per turn. Individual context and response
bounds remain explicit. Ambiguous asynchronous duplicates are skipped, not
associated with an arbitrary latest request. Host verifier callbacks execute
outside the producer mutex. Persistence remains ordinary bounded resource
publication; expensive native sensitivity/evaluation stays in the background
qualification path.

Intervened execution, unsupported input-resource state and incomplete output are
not relabeled as original reference execution. A bounded source may skip a case;
these operational limits are not model quality thresholds.

## Verification scope

Model-free native contracts exercise normal chat observation, disabled host
behavior, observer exceptions, provider execution receipts and actual resource
publication. A controlled host verifier supplies a fixed independent tool goal;
its source is explicitly `controlled_experiment`. A failed execution followed by
success yields one pending observation and one positive-only source, with exact
contexts and a failure reference but no fabricated control. Text claiming approval
and a disabled tool-use policy cannot publish verified material. Python imports
that actual native export and checks the existing qualification boundaries.

These are runtime integration tests with controlled inference/tool fixtures.
They do not establish naturally occurring production repairs, learned improvement
or standalone sideband behavior. To produce admitted live positive data, the host
must enable its existing collection policy and supply either the existing
workflow proof or a registered verifier for the actual task contract. Merely
enabling capture does not establish semantic correctness.

See [registered task contract validation](results/2026-12-21-live-task-contract.md)
for concrete pass/fail examples and the model-free test scope.
