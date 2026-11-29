# Attention read opportunities: local Qwen3 diagnostic

## Question and frozen protocol

Does the timing of one recirculation intervention change later attention reads,
and does restoring the intervened token's K or V remove any answer-margin effect?
This is a diagnostic experiment, not a controller or a selection/promotion rule.
It does not presume that attention weights identify semantic functions.

The frozen model is Qwen3-0.6B Q8_0, CPU, one thread, one sequence, one token per
decode, F16 cache, non-fused attention throughout. The two fixed layer-input pairs
are 7 -> 2 and 11 -> 4, alpha 0.03, beta 1, exactly one additional pass. All six
pair/anchor combinations are reported on each of twelve evaluation cases.

All layer indices are zero-based. Source/destination indices name layer-input residual boundaries; layer 16 names the observed attention/cache layer.

The three anchors are defined from input structure before examining outcomes:

- `write`: final token overlapping the action sentence, including punctuation.
- `read`: final token overlapping the quoted entity reference in the question,
  or the first token overlapping the question's first character. Development
  chooses between these rules using baseline attention only.
- `late`: penultimate prompt token, so at least one ordinary token remains to
  consume the changed KV history before continuation scoring.

The read choice maximizes mean baseline attention mass to the old-state endpoint
and action endpoint, averaged equally over all sixteen query heads and twelve
cases; entity wins ties. No answer labels, margins, gradients or holdout outcomes
participate. `attention-analysis.py select` records data/trace/manifest hashes.
These endpoint measurements can miss information carried at other positions. The quoted reference endpoint can be a closing-quote token; it is not claimed to
be a tokenizer-independent entity feature. Exact token IDs, byte lengths and
rendered prompts are recorded to audit anchors.

All anchors compare baseline, exact identity replay, norm-matched deterministic
unrelated direction (seed 20261129), and ordinary recirculation. Only the `write`
anchor additionally restores baseline K, V or both at cache layer 16 and the
intervened logical position, in separate contexts before suffix replay. This
keeps the causal write-path test distinct from the timing comparison.

## Integration and invariants

`attention-observer.h` is a local read-only adapter to the existing graph eval
callback. It consumes actual `kq_soft_max-16` output, after the model's Q/K
normalization, RoPE, GQA expansion, score transformations and mask. It does not
reconstruct QK scores. Flash Attention is explicitly disabled because it does
not expose these rows. Results cannot be numerically equated with older fused
attention studies; this non-fused path also has its own accumulation precision.

The only shared PoC seam is optional observer arguments on `make_context` and
`llama_backend`. Existing defaults retain their previous behavior. The core and
public cache interfaces are unchanged. Normal exclusive cache metadata maps
physical columns to logical positions; unsupported layouts fail closed. The
observer checks every probability, all row sums (tolerance 1e-4), head dimensions,
and zero mass on unmapped/future rows (tolerance 1e-7). Export is bounded to four
focus positions plus each head's entropy and top three positions. All sixteen
heads are retained; grouped query head mapping is division, not modulo.

`attention-study.h` owns isolated prefix snapshots and trials. Pass A logits are
preserved at the treated token; Pass B commits replacement KV. Attention rows
are tagged A/B. Primary read comparisons use A rows only; internal B rows remain
separate in raw evidence. Continuations are teacher-forced independently from
the same saved prefix, using each branch's actual tokenization. The margin is
summed expected log probability minus summed incorrect log probability, as in
previous studies; unequal token lengths remain a limitation.

Each baseline is checked against a fresh non-observed dense-attention run.
Every branch's token log probabilities must agree within 1e-4. Identity replay
has the same check, and actual control/treatment patch norms must agree within
1e-4. Generic KV restore validates model/layout/position and continuation readiness.
A printed PASS counts only with process exit 0 and a complete validated trace.

## Data and analysis limits

Each split has two disjoint content families, two templates and three operations:
retrieval, target update, distractor update. All operations occur in every
family/template cell. Languages are balanced by alternating English/Swedish
across family/template; entity/location spellings remain fixed across languages.
This is a balanced fractional design, not a fully crossed language study:
three-way content/template/language interactions are aliased. It cannot establish
language-specific causal mechanisms. The extra spatial fixture supplies the
existing experiment loader's control reference and is not an evaluated case.

Report every case, mean/median gains, regressions, control-specific differences,
paired read-minus-write/read-minus-late differences, and restoration effects.
Bootstrap intervals resample cases (2000 deterministic draws), never heads or
tokens. They are exploratory pointwise intervals, without multiplicity correction;
related cases are not independent evidence of a general winning configuration.
Per-head A-row attention changes are included alongside behavioral outcomes. Identity entropy/focus-mass differences are independently checked within 1e-4. Wall timings include context creation, observation and validation overhead; they are diagnostic costs, not an isolated throughput benchmark.

A positive `full margin - restored margin` means the restoration lowered the
margin relative to full recirculation. It is not an explained fraction and does
not identify an isolated addressing circuit. Restoring a complete layer's K/V
can affect several heads and downstream paths. Negative results are retained.

## Running

Build `llama-recirculation-poc` with the existing ccache-enabled configuration;
build `test-agent-recirculation-attention` and run `ctest -L recirculation`.
Then, from the repository root:

```bash
pocs/agent/recirculation/run-attention-study.sh \
  /path/to/Qwen3-0.6B-Q8_0.gguf /tmp/new-attention-run
```

The runner refuses existing traces. It records inputs, runs development, freezes
selection, runs evaluation and validates the report. The runner archives local PoC sources and data, including untracked files, alongside the tracked patch. No weights,
new learned adapter, MCP tool, FlyDelta promotion or production trigger is added.


## Recorded Qwen3 result

The development choice was `entity`: mean historical endpoint mass 0.029004,
versus 0.025510 at question start. An initial diagnostic sum included non-historical
focus positions; correcting it left the selected rule unchanged. Both the file
consumed by the evaluation and the corrected scores are archived. No evaluation
outcome participated in this correction or changed the intervention configuration.

The full evaluation completed with exit 0 and all 72 cells. The main observations:

- 7 -> 2 at `write`: mean gain +0.035641, median +0.038042, 9/12 improvements,
  and mean +0.020884 versus the norm-matched control.
- 11 -> 4 at `write`: mean gain +0.035658, but negative median -0.017248 and
  7/12 regressions. Its positive mean is not a consistent per-case benefit.
- `read` and `late` have negative mean gains for both pairs. All paired timing
  intervals include zero; this study does not establish a superior read trigger.
- K restoration changes measured layer-16 focus probabilities (maximum absolute
  difference 0.008941). V restoration leaves those weights exactly unchanged,
  while it can change the answer margin. Restoring K and V together has the same
  layer-16 attention weights as K restoration, but different downstream behavior.
  This is consistent with QK addressing and V content being distinct paths, not
  evidence that a particular semantic retrieval circuit has been identified.
- Restoration effects vary across cases and pairs. They are non-additive and
  must not be converted into percentages of an allegedly explained benefit.

All baseline-gain bootstrap intervals include zero. The pointwise interval for
11 -> 4/write versus the disturbance control is positive, but the study has
multiple comparisons and related templates; it does not establish a deployable
selection policy. The positive 7 -> 2/write mean and 9/12 improvements remain a
useful measured effect on this set, without being a general guarantee.

See [the complete result table](results/attention-qwen3/evaluation-report.md),
[per-case outcomes](results/attention-qwen3/evaluation-report.cases.csv),
[verification](results/attention-qwen3/verification.json), and the compressed
raw/per-head artifacts beside them. Summed cell wall time was 1273 seconds,
including instrumentation and validation. Early contract builds overlapped a
small part of the run; these timings are not an isolated performance benchmark.


## Offline mechanism follow-up

The [K/V reanalysis](results/attention-qwen3/mechanism-report.md) reuses the same
twelve 7 -> 2/write cases and raw trace. It separates G, E_K, E_V, E_KV and J by
operation and outcome group, checks identical query/head/endpoint masks, and
records unavailable full-span masks. No new inference or intervention was run.
The [prospective protocol](attention-mechanism-protocol.md) defines two independent
replication hypotheses; these historical cases do not verify a trigger.


## Independent inspection-end replication

The [new 36-case replication](results/retrieval-replication-qwen3/README.md)
retains the mechanism and restricts execution to 7 -> 2/write. Its retrieval
signal did not reproduce under the predeclared criteria. The earlier 4/4 finding
is historical hypothesis-generating evidence; it is not a trigger validation.
See the sealed [protocol](retrieval-replication.md), all cases, uncertainty,
G_K and the four-category outcome table in the replication artifacts.
