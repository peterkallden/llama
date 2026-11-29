# Oracle Opportunity Test v1

## Scope and interpretation

Diagnose whether the frozen model and four predeclared interventions offer useful
margin opportunities, before building another WHEN/WHERE predictor. This is a
bounded synthetic entity-location/state-tracking study, not a global upper bound
on Recirculation, reasoning, coding or free-generation quality.

No weights, extra iteration, learned controller, cache/public interface or FlyDelta
policy is added. The existing A/readout/B replay, KV contracts, CPU one-thread,
F16 cache and non-fused attention profile remain unchanged. Qwen3 0.6B Q8_0 has
SHA256 `9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031`.
Layer indices are zero-based; alpha is .03 and beta 1.

## Fixed search and matched controls

The ordered candidate set is 7 -> 2/write, 7 -> 2/read, 11 -> 4/write, 11 -> 4/read.
`write` is the end of the inspection sentence for retrieval, or the corresponding
action sentence for target/distractor updates. It is not the original fact binding.
`read` is the previously defined quoted entity endpoint within the question,
not the first question token. Tokenization and exact byte spans verify both.

Each candidate has baseline, identity, norm-matched unrelated control (same seed
20261129) and Recirculation arms. There are no K/V-restoration arms in this study.
Both oracles search exactly four interventions and may abstain at zero cost to
the measured margin. Baseline computations are repeated for validation, but their
branch token scores and margins must agree within 1e-4 across all four candidates.
Every gain is calculated against one common baseline for that formulation.

`oracle-opportunity` is an execution profile of the existing attention study,
restricting its grid and arms. Original full-map and fixed-write profiles retain
their prior defaults. The shared case loader keeps its default limit of 64; only
oracle execution/preflight explicitly requests a bounded 160-case budget (144
formulations plus the excluded fixture). Its hard maximum is 256. Dense attention, observer neutrality, identity, actual norm,
finite margin and query/head/endpoint availability checks fail closed.

## Data and pairing

The full batch has 24 new content scenarios, each with retrieval, target update
and distractor update and two semantic formulations A/B. That is 72 paired units,
144 prompt formulations and 576 candidate cells, with 2,304 scored arms plus
reference computations. This can take hours on CPU one-thread; the full run is
not part of the implementation smoke. There is no automatic search-budget growth.

A and B preserve objects, initial facts, operation, expected/incorrect answers
and language. Wording of facts, action, neutral context and question changes;
positions are resolved separately using the same semantic role. Across scenarios,
objects/places, English/Swedish syntax, templates and neutral-context distance vary.
Margins sum teacher-forced branch log probabilities; answer strings may have
different token lengths. No free-generation solution quality is measured.
These variations are not independent factorial causal tests. Related templates
and synthetic examples limit generalization. Names are disjoint from the preceding
attention/retrieval datasets; previous cases are not pooled into these results.

A separate `--smoke` batch contains one historical scenario and two formulations,
only eight candidate cells. It is explicitly marked `mechanical_smoke`, never
counted as independent scientific evidence and never used to select new parameters.
A loader-required spatial fixture is excluded from both datasets' measurements.

## Three diagnostic levels

1. Fixed intervention: report each candidate's gain and corresponding control
   gain separately over every case. Do not call the best observed fixed candidate
   a generalizing winner.
2. Oracle with abstention: per formulation compute R = max(0, G_1,...,G_4), and
   the identical maximum over its four control gains C. Report R, C and R-C.
   A positive raw maximum is expected even for noisy effects. It is not evidence
   of useful transfer or a deployable trigger. This oracle uses answer labels.
3. A-to-B stability: choose R's candidate on A only, then apply that candidate's
   already measured effect on B. Choose the control candidate independently on A
   and transfer it to B in the same way. Never select or revise using B labels,
   never fall back to a better B candidate, and never clip a negative B effect.
   An A abstention contributes zero and remains in all unconditional statistics.

For choice on A use the exact largest gain, abstaining if that maximum is <=
1e-4. Exact ties use the declared candidate order. The raw oracle still retains
small positive maxima below that tolerance; do not confuse it with the tolerant
choice. Report chosen indices, selection coverage, negative transfers and every
paired unit. Even positive A-to-B stability is assisted by A's answer labels;
it is not an online predictor or independent task-generalization proof.

The report includes a separately frozen reporting threshold (default .02 margin
units) for counts. It is descriptive and has no calibrated correctness meaning;
it cannot be adjusted after observing outcomes or used as a new controller.

## Uncertainty and evidence

Mean, median, numerical sign counts, threshold counts and percentile 95% intervals
use 10,000 deterministic bootstrap draws (seed 20261129). Resample whole content
scenarios, keeping all operations and both formulations together. Do not treat
144 formulations, 72 paired units or attention heads as independent observations.
Intervals are exploratory, pointwise and unadjusted for the multiple comparisons.
No stage-C predictor or training is implemented in this experiment.

A materially positive oracle gap over the equally optimized control oracle,
together with positive transfer stability, would motivate a separately frozen
prediction study. A positive in-sample maximum alone does not establish that
selectivity is the bottleneck. Tiny, unstable or control-like opportunities only
limit conclusions within this candidate/task/metric space; they do not prove
that every Recirculation mechanism lacks potential. No policy promotion follows.

## Execution and artifacts

Prepare the full batch without loading the model:

```bash
python3 pocs/agent/recirculation/oracle-opportunity.py prepare /tmp/oracle-full/frozen
```

The seal binds cases, paired identities, candidates, baseline/control budgets,
read rule, numerical/reporting thresholds, runtime and analysis sources. Existing
inputs are never overwritten. Full execution is explicit:

```bash
pocs/agent/recirculation/run-oracle-opportunity.sh \
  /path/to/Qwen3-0.6B-Q8_0.gguf /tmp/oracle-full
```

For the functional smoke use a different output directory:

```bash
pocs/agent/recirculation/run-oracle-opportunity.sh \
  /path/to/Qwen3-0.6B-Q8_0.gguf /tmp/oracle-smoke --smoke
```

The runner verifies model/binary/source identities, runs a tokenization-only
`oracle-preflight` over the complete batch before any decode, records status and keeps
full traces/logs plus JSON, case/selection CSVs and Markdown. Reporting streams
bounded trace events and retains only score summaries, rather than loading the
full attention archive into memory. All attention rows remain in the raw trace;
only endpoint observations are complete, not full semantic token spans.

The one factual pairing is by declared scenario/operation, not by token indices.
Manifest, missing/duplicate candidate, common-baseline, unequal-budget, non-finite
score, incomplete-pair and tampering failures stop reporting. No case is silently
filtered. Model-free contracts include a positive control-oracle maximum without
Recirculation benefit and negative B transfer despite a positive B oracle.

The implementation also validates the prepared full batch with the real Qwen3
tokenizer without running its model forward pass. A separate historical A/B smoke
exercises the actual four-candidate replay, common-baseline and reporting chain.
Scientific full-batch results remain unrun until explicit full execution.
