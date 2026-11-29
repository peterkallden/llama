# K/V mechanism diagnosis and prospective replication

## Status and scope

This is a local prospective protocol, written after the original twelve-case
result and before any new inference or new replication data. It is not an
external preregistration and the current cases are not confirmatory evidence.
The offline reanalysis is locked to 7 -> 2 at `write`, alpha 0.03, beta 1,
attention/cache layer 16, one extra pass, all sixteen query heads, and the
previously selected entity-end query. All layer indices are zero-based.

No Recirculation, cache, attention runtime, controller or production behavior is
changed. The new `mechanism` stage extends the existing offline analysis CLI.
It reads the original compressed trace; it never loads a model.

## Reanalysis contract

The decompressed trace hash, dataset hash, manifest hash and frozen selection
hash must match the original evaluation report. The full 72-cell map must still
pass the existing correctness/coverage validator before the twelve fixed cells
are analyzed. Every selected cell must contain baseline, identity, norm-matched
control, full Recirculation, K restoration, V restoration and joint restoration
inside that same experiment record. No cross-run join or missing-arm imputation
is allowed. Continuation margins are recomputed from their token log probabilities.

The trace's generic configuration event contains unused CLI layer defaults
8 -> 3 and window-round defaults. The study overrides layers for each cell and
runs one B pass; the authoritative pair is the per-cell 7 -> 2 record. This is
verified against `attention-study.h`, the recorded schedule and the archived
source snapshot. The trace records base revision 7c53a37a53 plus local changes;
the complete experiment was subsequently committed as f1a4b3a05d. It must not be
described as having run from a clean f1a4b3a05d checkout.

For each case preserve all raw margins and define:

- G = M_R - M_0: full intervention gain relative to baseline.
- E_K = M_R - M_K; E_V = M_R - M_V; E_KV = M_R - M_KV.
- J = E_KV - E_K - E_V, without normalization or magnitude filtering.

E > 0 means that restoration lowered the margin relative to full intervention;
it says nothing about absolute quality without G. Positive J means a larger
joint restoration effect than the additive expectation, negative J a smaller one.
Also distinguish merely lowering a positive gain from eliminating it: elimination
requires G > 0 and M_restored <= M_0. Keep negative/zero G and both signs of E/J.

Report mean, median and sign counts overall, per operation and in outcome-defined
improved/worsened groups. The latter are post-outcome descriptions, not a trigger
validation. Pearson associations are case-level descriptive summaries; G/E share
M_R algebraically. Undefined associations remain null with a reason. There is no
head-level significance test or selection of a favorable head/query/token mask.

## Attention coverage

Use exactly the same entity-end Pass A query, head and token masks in all arms.
Equal-weight averages of all sixteen heads are case-level summaries; the full
192 matched case/head observations are exported. Internal B rows are excluded.
UTF-8 byte spans, token byte lengths and token IDs verify the semantic anchors.

The common exported masks contain the old-state endpoint and action endpoint,
not all tokens of either semantic span. Partial top-three lists cannot fill the
gap. Full span coverage is explicitly false and its missing positions are saved.
The action endpoint has a different role by operation:

| Operation | Old endpoint | Action endpoint | Target update | Distractor update |
| --- | --- | --- | --- | --- |
| retrieval | target's initial binding | inspection without movement | absent by design | absent by design |
| update | target's previous binding | target's latest update | endpoint only | absent by design |
| distractor | target's still-current binding | distractor's update | absent by design | endpoint only |

Consequently, action-attention correlations cannot be pooled and interpreted as
attention to a relevant update in all three groups. These data do not establish
the full source, semantic content or a specific retrieval circuit.

## Observations motivating independent hypotheses

Retrieval has G > 0 in 4/4 cases, mean G +0.064685, and E_K > 0 in 4/4.
Target update has G > 0 in 2/4, mean G -0.016220, and mixed E_K (2/4 positive).
Distractor update has G > 0 in 3/4, mean G +0.058457, also mixed E_K (2/4 positive).
Thus the original 9/12 observation is not a target-update improvement claim.

Across positive-G cases, K restoration lowers the margin in 6/9 and eliminates
the gain in 2/9; V lowers it in 5/9 and eliminates it in 3/9. In retrieval these
counts are K 4/4 (2/4 eliminated) and V 2/4 (1/4 eliminated). No general K-dominance
or general V-dominance follows. V-restored layer-16 focus probabilities remain
exactly unchanged at the fixed query, while its margin effect changes sign.

J is negative in 7/12 overall; the retrieval J median is positive despite a
negative mean. Target update has negative J in 3/4, mean -0.062867 and median
-0.118103. This is non-additive behavior under these interventions, without a
stable universal interaction sign. It is not a unique causal decomposition.

One explicit counterexample to confusing mechanical contribution with utility:
attn-evaluation-1-1-update has G -0.120605, E_K +0.131866 and E_V +0.200371.
Positive E_K/E_V here sustain an intervention that is worse than baseline.

## Two falsifiable hypotheses for a new matched batch

Keep 7 -> 2/write and all existing doses, query/head masks, arms and KV contracts.
Do not introduce a read trigger, learned transport, mask or extra iteration.
Use 24 new independent content families, each forming a matched triplet of
retrieval, target update and distractor update (72 evaluated cases). Within a
triplet keep objects, initial bindings, question, language and template fixed;
change only the operation sentence. Balance language/template assignments across
families, without claiming an independent language effect. New names and wording
must be disjoint from the current development/evaluation cases. Freeze data,
manifest, token-anchor rules and the analysis revision before any quality output.

**H1: K-restoration dependence differs by operation.** For each matched family
compute D_K = E_K(retrieval) - E_K(target update). Predict mean D_K > 0.
This predicts an operation-specific intervention effect, not a quality gain.
Report G for every operation separately, including all negative-G cases. Do not
condition the primary hypothesis on membership in the improved subset.

**H2: Target updates have a negative non-additive restoration effect.** Predict
mean J(target update) < 0. Median J and sign counts are secondary diagnostics.
A mixture of opposite signs or a mean near zero does not validate a generic
interaction rule. Restoring both components is never assumed to return baseline,
because other cache layers remain treated.

Resample complete independent-family triplets, never heads or tokens. For a
prospective confirmatory interpretation, use 10,000 deterministic bootstrap
draws (seed 20261129), and 97.5% two-sided intervals for each of the two primary
hypotheses (Bonferroni-style adjustment). Support H1 only if its lower bound is
above zero and H2 only if its upper bound is below zero. An interval spanning
zero is inconclusive; an interval entirely in the opposite direction contradicts
the corresponding prediction. These are approximate bootstrap intervals, not
finite-sample guarantees. No optional stopping or replacement of difficult cases.

Before interpreting either hypothesis require exit 0, complete matched arms,
identity/observer-neutrality/norm gates and query/head/mask alignment. V-only
restoration should leave observed-layer QK attention weights unchanged within
the existing 1e-4 numerical tolerance; an unexpected violation is a mechanism or
instrumentation investigation, not evidence for the quality hypothesis.

The present CLI intentionally validates the original twelve-case experiment.
Parameterizing the offline batch-size/manifest contract for this new batch is a
future preparation step, before new inference, not something already evaluated.
Even replication of H1/H2 would not validate an online FlyDelta trigger: that
requires a separately frozen predictor and an independent quality/cost study.

## Reproduce the current offline report

```bash
python3 pocs/agent/recirculation/attention-analysis.py mechanism \
  pocs/agent/recirculation/results/attention-qwen3/evaluation-trace.jsonl.gz \
  /tmp/attention-mechanism-report.json \
  --selection-file pocs/agent/recirculation/results/attention-qwen3/selection.json \
  --reference-report pocs/agent/recirculation/results/attention-qwen3/evaluation-report.json
```

The JSON, signed per-case CSV, matched per-head CSV and Markdown report share the
output basename. Model-free tests live in `test-attention.py` and the existing
`llama-agent-recirculation-attention-data-ctest`; no C++ build is needed.
