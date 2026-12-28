# Shared learning ingress

The daemon uses one request-owned learning facade for workflow, planning,
reflection and research observations. It wraps the existing specialized teaching
producer and uses the existing resource store and transaction ledger.

## Collection and inference are separate

```json
{
  "runtime": {
    "adaptation": {
      "capture": true,
      "collection_allowed": true,
      "source_class": "natural_observation"
    }
  }
}
```

Both collection switches must be enabled. Existing learning-domain policy still
applies. `source_class` is a host attestation: `unknown`, `natural_observation`
or `controlled_experiment`. Controlled tests must use `controlled_experiment`;
this classification does not grant training approval. Changing it requires a
restart. Existing configurations retain their natural-observation producer
classification.

ALC may run while ordinary learning observations are collected. Its immutable
runtime version remains pinned. Original-reference capture, scoring and extra
internal interventions remain prohibited inside that adapted context. ALC
qualification obtains reference data through the existing separate frozen-model
execution path. Simultaneous FlyDelta/ALC inference activation remains unsupported.

## Observation identity and lifecycle

The resident host obtains model/execution identity once when collection is
configured. Every server generation result carries the identity of its resident
model: base GGUF digest, profile, tokenizer/template fingerprints, execution
settings and active ALC version/artifact digest. A missing identity stays unknown.
The tokenizer identity conservatively includes the whole GGUF identity; it does
not assert equivalence of tokenizers from different model files.

`agent_learning_producer` remains the observation facade. An inference decorator
observes all generation purposes, including tool-free reflection and research,
without adding model calls. Backend batch exceptions are observed and rethrown;
observation does not retry the backend. Existing tool, answer and workflow callbacks continue
to produce their established verified material.

The facade writes bounded, immutable resources:

- `learning_decision` / `learning-decision.v1`: prepared generation inputs,
  exposed output/status, purpose, sequence, scope and execution identity.
- `learning_attempt` / `learning-attempt.v1`: plan/workflow revision, step
  outcomes, evidence references and available research progress. A request-exit checkpoint also retains partial/failure state without rerunning
  teaching completion. Historical
  expectations are marked unknown when they were not recorded before evaluation.

These generic resources are pending candidates. They never claim
`reference_execution`, successful repair, host verification or training approval.
Existing resource scopes and authorization apply; namespaces remain provenance
for the single model-wide learning pipeline.

Resource payloads are bounded to 1 MiB per observation and 16 MiB/128 records per
request-owned facade. Repeated content is detected in memory and against stored
resources for the same turn; persistence cannot silently proceed when its
idempotency lookup is unavailable. Budgets, persistence errors and completion
counts are diagnostic and never fail, repeat or regenerate the user's turn.

## Qualification and ALC

The existing material importer recognizes generic observations as candidates,
preserves their identity/classification and reports missing typed verification.
Forged source origin or self-approval is not accepted. Existing FlyDelta resource
formats and their stricter approval checks remain compatible.

A successful existing workflow can still produce `flydelta_verified_execution`
through registered before/after checks or result contracts. These derived sources
carry the actual source-execution identity. Qualification checks its model digest
against the configured reference binding, then separately replays and verifies
unmodified-model execution. It does not relabel an adapted source activation as
an original-reference activation.

Only verified material with complete contexts proceeds to the existing study-job
builder. Task partitions, semantic verification, original reference acquisition,
replay, size-budget checks, Pareto analysis and versioned updates remain separate
stages. Observation success is not training admission; training success is not
production activation.

## Framework execution and historical pilot scope

Learning validation enters through the existing daemon `run_turn` command and
its normal runtime host, registered workflows, model-facing dataset inventory,
argument binding, tool repair, native tool providers and result verification.
The resulting resource catalogue feeds the existing material collector,
qualification and learner. There is no separate tool executor or teaching-data
producer for model experiments. Controlled dataset fixtures are input data;
the actual registered backend computes their results.

The earlier direct-generation pilot bypassed normal dataset-handle projection,
schema-derived workflow action grammar and tool-repair orchestration. It
calculated numeric fixture results itself and
constructed workflow proof records. Its executable target has been removed.
Its retained results are historical diagnostics, not evidence that the ordinary
workflow/repair path was exercised. The standalone recorded-context replay is
also diagnostic only; it does not replace daemon-level workflow validation.

## Verified checkpoint (2026-12-22)

The daemon, CLI, MCP stdio server and affected native validation tools build.
Seven CTests and 65 distinct Python tests passed, with no remaining skips in
those checks. The native GPU probe verified source identities for scalar and
batch execution, bitwise-equal disabled/restored reference logits, and native
predictor parity with Python. Separate daemon runs collected one pending decision
with ALC disabled and one with version `v00000003` enabled.

The locked controlled pilot produced 11 decision observations, two workflow
checkpoints and two verified positive tasks. Fresh unmodified-model execution
independently verified both positive tasks. Qualification also retained two
original-reference records; these do not constitute additional independent tasks.

Study construction correctly stopped before creating a training job: it had one
training task and one calibration task, but required two training tasks, one
evaluation task, one retention task and two distinct training families. The three
statistics tasks emitted undeclared compact-DSL fields such as `select`, `count`
and `mean`, including after bounded parser-error feedback. They remain pending
observations. The numeric aggregation fixture preserves valid optional `as`
names and validates both input and output against registered catalog schemas.

No update or post-training validation ran. The reference store remained at
`v00000003`; the GGUF digest was unchanged. This checkpoint establishes observation,
qualification and readiness-gating integration, not a trained behavior improvement,
natural-data readiness or production publication. Completing the training
checkpoint requires qualified material for the missing locked study roles.

## First exploratory update

The qualified training task subsequently supported one isolated original-reference
update using `ContinualSideband.observe` and `prepare_update`, followed by
publication within the shadow store only. This route does not require full-study
coverage. It reused three replay observations and changed `v00000003` to
`v00000004` at the same 110,628-byte parameter size, with decoder and normalization
frozen. The preassigned calibration task did not enter fitting or replay.

A single-boundary downstream comparison on that calibration task produced the
same contract-valid DSL response before and after the update. The original
production/reference store remained at `v00000003`. The full multi-update study
and its evaluation/retention coverage remain separate requirements.

The downstream adapter now forwards existing workflow-check, result-requirement
and grounded-answer contracts to the native verifier, in addition to dataset
contracts. Unsupported contract kinds remain unknown. Prepared `model_tools`
contribute to format applicability, and native parser verdicts are preserved.

## Preserve authorized host argument bindings

The existing workflow selector notifies the same request-owned learning facade
after its normal dataset-handle resolution, host argument merge and validation.
The observer associates the exact model-authored call with the canonical call
returned by that host stage. At the existing provider-result observation seam,
a unique explicitly bound decision may also retain later host argument additions
from workflow materialization. All previously bound fields must match exactly;
changed values and ambiguous candidates are not associated. The stored binding
records the actual final execution arguments. It changes neither generation nor
execution.

This association matters because model-facing `dN` handles and omitted host-owned
fields need not equal the arguments later supplied to the provider. Exact raw
argument matching alone loses that generation/execution relationship.

When a binding changes the call, the existing source producer retains a bounded
`host-tool-decision-binding.v1` record containing the observed model and execution
calls. Its normal source/verifier resource retains this provenance. The native
qualification verifier can replay that exact binding for the exact observed
model decision. It does not infer a dataset from an arbitrary alias, rewrite a
new model answer, or accept a binding that conflicts with the original executed
call. Previously stored unbound sources retain their existing behavior.

The binding is observation metadata, not proof of task correctness. Actual
registered tool results and workflow/claim verification still determine whether
material can proceed to learning. Failed tool execution and failed repair remain
pending observations until an independently verified correction exists.

## Framework-path verification

A real GPU daemon run of the existing controlled Sales task exercised the normal
registered workflow, `d5` inventory reference, schema-derived argument grammar,
Cozo backend and tool repair. The backend rejected `group_by: None` and the model
failed both reflection-DSL repair attempts. After binding retention, the existing
collector imported the genuine failure with its raw decision and final host
arguments. Existing qualification kept that failure and all other observations
pending; no successful correction or training update was fabricated.

Three focused CTests and thirty Python tests passed. The direct numeric pilot
source/target/executable are retired. This verifies framework integration and
failure-data retention, while successful repair learning remains unproved for
that task.


## Argument repair and learning observations

Compact-DSL validation repair uses the existing schema grammar projection for
one host-selected tool. Its output starts with `reflect revise`, followed by the
complete corrected argument fields. The effective schema is shared with JSON
repair, including any host-declared missing required argument. An unavailable or
unsupported projection fails safely before inference; it does not fall back to
unconstrained generation.

This branch receives the original request, failed execution observations and
registered tool contract. Ordinary answer-review checklists, draft assessment,
phase verdicts and task-outcome output instructions are excluded from argument
repair. The original host replacement checks still bind the failed step and
registered tool, and native validators still enforce semantic constraints.
Constrained syntax alone neither proves a successful repair nor approves a
learning target. Only actual execution and the existing verification path can
provide that evidence.


## Retained failures and later repairs

Observed failures remain unapproved material with their original context, output,
execution identity and native failure evidence. The importer exposes their
context as `contexts.failed`, retaining the existing source payload unchanged.
When a later source explicitly supplies `failed_context_ref`, that context is
also imported under `failed`; `failed_event_ref` remains in the source payload.
Collection refreshes retain cached contexts for pending failures even if a later
resource read expires. Retaining history does not remove admission issues or
approve training. Optional history-read errors are reported separately from
learning-admission issues, so they cannot block an independently verified
positive-only example. These roles are historical evidence, not automatically a
baseline/positive pair.
No relationship is inferred from a matching tool name, task text or namespace.
A later verified teaching relation can explicitly reference the retained context
through the existing baseline/conditioned/control admission path. The current
live producer's automatic previous-failure association is request-local; archive
retention does not imply automatic matching across future requests.

Verified positive-only state learning and original-reference residual learning
remain available without a failed counterpart. Contrast-based correction learning
uses verified repair pairs. Imported text SFT/DPO corpora require their own target
adapter and do not directly become residual-training observations. Negative-only
behavioral unlearning or preference optimization is not implemented by the current
ALC sideband trainer.

## Model assessment and training permission

The host can opt into bounded post-turn assessment of saved model decisions:

```json
{
  "runtime": {
    "adaptation": {
      "capture": true,
      "collection_allowed": true,
      "review": {
        "mode": "ask",
        "partition": "train",
        "min_confidence": 0.75,
        "min_reuse": 0.65,
        "stages": {
          "reasoning": {"min_confidence": 0.85}
        },
        "max_candidates": 4,
        "max_context_chars": 16384,
        "n_predict": 384
      }
    }
  }
}
```

When `runtime.adaptation.alc.enabled` is true, the default review mode is
`always_train`. With ALC disabled, it is `collect_only`: no assessment inference,
consent question or new imitation approval is produced. An explicit `review.mode`
always overrides this default; policies containing only thresholds inherit it.
`ask` and `always_train` use the same source
checks, model assessment and thresholds. Stage overrides inherit unspecified
global thresholds. Changing the review policy requires a daemon restart.

`max_context_chars` bounds the UTF-8 bytes of the serialized review user payload:
selected examples (source reference, stage, original messages and candidate output)
plus host checks and JSON framing. The existing configuration name is retained for
compatibility. Replay-only grammar, tool definitions and execution metadata remain
in the saved observation but do not consume this budget. Oversized examples are
skipped without truncation. A separate token-capacity check covers both system and
user messages and reserves space for the assessment output.

Only complete, identified, replayable text generations enter assessment. The
model receives exact bounded source observations plus available host failure
checks. It returns compact DSL constrained by the existing schema grammar
projection and codec. Duplicate/unknown source references and invalid scores are
not admitted. This assessment is auxiliary: unavailable model capacity, incomplete
assessment or persistence failures leave material pending and never repeat the
user's task. Assessment calls are not recursively collected as teaching targets.

A recommendation must pass both confidence and expected-reuse thresholds.
`always_train` records standing training permission. `ask` uses the existing
native host decision interaction, presenting source references, excerpts and
assessment reasons. A declined form, cancellation or missing reply grants no
training permission. Hosts without resumable input support retain pending
observations. The JSONL daemon's direct `run_turn` is such a surface; resumable
assignments use the existing assignment-operation/interaction owner.

The host retains the completed task result and an explicit `learning_review`
continuation. Resumption handles the consent decision without rerunning the plan,
research, tools, or assessment, including when the original plan is terminal.
No process-restart recovery of a resident interaction is implied.

The immutable `learning_admission` resource binds the source decision, model
assessment, its exact model inputs/grammar/output and execution identity, applied
thresholds, declared producer
partition and permission outcome. Task partition grouping follows the exact
source task fingerprint, never its namespace or just its generation stage. `semantic_verification=model_assessed` stays
explicit. Human permission and standing permission are not relabeled as
host-verified semantic proofs.

### Background imitation learning

Approved generic observations use the explicit `reference_imitation` objective.
The existing collector/importer loads their recorded input without rewriting the
prompt or supplying an expected answer. The existing qualification tick makes a
separate frozen-original reference capture, checks the boundary/model identity,
KV precision, GPU execution and unchanged disabled/observed logits, and records
that this is reference verification rather than a truth certificate. No semantic
oracle is claimed for this objective. Existing verified tool-repair and
positive-demonstration objectives retain their stronger semantic checks.

The background learning-cycle configuration may add
`"reference_qualification": "/path/to/existing/qualification/root"`. Qualified
training-partition reference observations then enter the existing
`ContinualSideband.observe` queue and `prepare_update` trainer with replay.
Calibration/evaluation/retention observations do not enter that queue. Refreshes
retain immutable evidence and deduplicate existing inputs.

This produces a prepared version in the existing store, without publishing it or
activating it in inference, even if the separate verified-study publication
setting is enabled. Subsequent validation and publication remain separate.
These new review modes govern the model-assessed imitation path; they do not
retroactively revoke approvals or reconfigure separately authorized existing
FlyDelta/verified-study workers. Collecting sources does not activate ALC or
modify the frozen original weights.


### Representation consolidation

Optional algebraic/statistical consolidation runs inside the existing repair
study and is staged by the same background learning cycle. Reorganized factors
require fresh candidate-bound validation through `prepare_consolidated`; the
old append-only preparation contract is preserved. Consolidated versions inherit
a composed-function prior for subsequent updates, rather than silently reverting
to coordinate-dependent encoder regularization. See
[Versioned latent consolidation](../research/alc/latent-consolidation.md).


### Preserving learned corrections

Consolidation studies now apply a preservation eligibility gate before the
existing Pareto selection. It defaults to zero lost corrections, zero unknown
verdicts and complete coverage of the declared protected set. Study config may
set `preservation.max_lost`, `max_unknown`, `min_coverage` and `max_cases`.
Previously verified successes and their proof references survive in the same
versioned repair replay independently of reservoir sampling. Later jobs restore
the original verifier/case adapters; unavailable evidence stays unknown.

Preparation and publication bind preservation receipts to the exact candidate
and retained source scope. Ordinary reference-imitation updates can still be
prepared, but publication over a protected version requires preservation
validation too. Unregistered legacy repair replay is explicitly unresolved; no
historical success is inferred from fitting targets. These checks do not claim
independent generalization or alter original model weights. See the
[implementation and evidence](../research/alc/results/2026-12-24-preservation-gate.md).

### Host-attached answer evidence

For compact dataset answers, the model generates natural-language prose.
The host serializes the existing numeric evidence handles into the response
envelope consumed by the ordinary grounding and workflow checks. This applies
to all dataset sources. Model text is always serialized as answer text, even
when a line resembles a claim field.

Host-attached records establish the source values, not the correctness of every
sentence. Final workflow checks and response review still apply. Output-limited
generations remain incomplete and receive no completed evidence envelope.

Learning capture retains the original model output. The existing grounded-claim
imitation producer requires model-authored claims, so these prose-only answers
do not qualify through that producer. Host-generated fields must not be presented
as model-generated training targets. Other learning producers are unchanged.

Response-review traces retain the review action, task outcome, revision guidance
and checklist. `review_explanation_status` identifies missing guidance or the
literal copied placeholder `specific correction`. Other nonempty guidance is
recorded as provided, without certifying its quality. Budget-finalization errors
also include the action, outcome and original guidance so a rejected partial
answer can be diagnosed from the terminal error. Review prompts request a concise
explanation of the defect, supporting evidence and correction.

Excerpt review eligibility is shared across deliberate and research review.
The host offers compact part output only for completed reads with literal
content and a nonempty resource URI. Its grammar restricts excerpt observation
handles to that eligible set. Dataset metadata and query results remain usable
as evidence for issues and guidance without being eligible text excerpts.

Dataset review uses the existing saved query or inspection observation and its
evidence handle. The reviewer compares the answer with returned fields, values
and executed arguments. No additional read is required to re-establish a source
link already recorded by the host. Defects use existing issues and evidence IDs.

Workflow read reuse resolves deterministic host argument bindings before offering
read choices. Dataset schema, samples and queries share the existing explicit
read-reuse contract. Only identical completed arguments with retained successful,
untruncated evidence suppress a repeated read. Changed filters, positions or
intervening writes remain eligible. The workflow reconsiders its declared choices
using retained evidence when an identical query adds no progress.
