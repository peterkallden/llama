# Independent retrieval replication: locked protocol v1

## Question and relation to previous studies

This protocol replaces the earlier broader prospective operation/interactions
proposal as the next primary experiment. The original twelve cases remain
hypothesis-generating history; they are not pooled into this replication.

H1: one Recirculation intervention at the end of a no-movement inspection
sentence improves the later retrieval answer margin (G = M_R - M_0).
H2: restoring baseline K at that same position and cache layer 16 lowers that
margin relative to full Recirculation (E_K = M_R - M_K).
These are separate claims. A positive E_K with non-positive G is not a successful
intervention. The original fact-binding position is not the intervention site.
For the other operations use the corresponding target/distractor action endpoint.

## Frozen execution

- Qwen3-0.6B-Q8_0, model SHA256
  `9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031`.
- Frozen weights; CPU, one thread, one sequence, one token per decode; F16 K/V;
  explicitly non-fused attention throughout, as in the preceding experiment.
- Zero-based layer-input pair 7 -> 2, alpha 0.03, beta 1, exactly one extra B pass.
- Preserve Pass A readout, isolated prefix/trial KV, causal suffix and continuation
  scoring. Layer-16 K/V restore is limited to the treated action endpoint.
- Baseline, exact identity, deterministic unrelated norm-matched control (seed
  20261129), full Recirculation, restore K, restore V, restore K/V.
- Existing entity-end read query, all sixteen heads, same endpoint masks in each
  comparison. No best-head/query selection and no full-span attention inference
  from truncated top-three positions.

`attention-replication` only restricts the existing `attention_study` grid to its
7 -> 2/write cell. It does not add an algorithm, public/cache interface or new
intervention. Existing study modes keep their previous default grid.
The generic CLI configuration still contains unused layer defaults; per-cell
layer indices are authoritative. The read rule must be the frozen `entity` rule.

## New matched data

Twelve new scenarios each provide retrieval, target update and distractor update,
for 36 evaluated cases. The same objects, initial states, syntax, question,
language and intervening sentences are preserved within each triplet; only its
action sentence changes. A separate spatial fixture satisfies the existing loader
contract and is excluded from analysis.

Content families are disjoint from the previous attention development/evaluation
families. Twelve object/place combinations use three templates and English/Swedish
syntax, balanced at two scenarios per template/language cell. Zero to three
neutral sentences precede the action; zero to two intervene before the question.
This varies information age and action-to-question distance without moving the
anchor. Distractor objects and incidental narrative are present. These variations
are not a factorial experiment identifying independent distance or language effects.
Families use distinct content but related templates; generalization remains limited.

`prepare` writes deterministic cases, copies the existing development-frozen read
selection and seals the dataset, manifest, analysis/protocol and runtime sources.
The frozen manifest is verified before inference and reporting. No case selection,
replacement, dose/layer/position adjustment or retuning after quality output.
A historical-case functional smoke is allowed before the new batch; it is never
counted among the independent results. Runtime/numerical failures remain failures,
not cases to discard. Source changes require a new recorded experiment version.

## Numerical classification

Use epsilon = 0.0001, matching the existing numerical comparison tolerance.
Positive means > epsilon, negative < -epsilon, and otherwise near zero. Keep
unrounded G, E_K, E_V, E_KV, J and G_K for every case.

The four strict-sign categories are both positive; positive G/negative E_K;
negative G/positive E_K; and both negative. Cases on either near-zero axis form a
separate category so those four counts plus near-zero count equal n. Also retain
the full 3 x 3 sign grid, including both-zero cases, rather than hiding tolerances
inside a binary success rate.

G_K = M_K - M_0 = G - E_K is calculated directly from margins and cross-checked
against the identity. J = E_KV - E_K - E_V remains signed, without normalization.
Report how often K-restored G_K is positive and how much gain remains. No
restoration effect is treated as an explained percentage or a semantic label.

## Primary assessment and uncertainty

Primary operation: all twelve new retrieval cases, without conditioning on G.
Report mean, median, numerical sign counts, four-category/near-zero counts and
all raw margins. To make "clear majority" operational before evaluation, require
at least 9/12 positive cases independently for G and E_K. The corresponding
primary claim is supported only if its scenario-bootstrap lower bound also
exceeds epsilon. Joint support requires both claims; always report the number
of cases where both are positive, independently of these aggregate rules.

Use 10,000 deterministic bootstrap draws (seed 20261129) over twelve complete
scenario triplets. Each draw uses the same scenario multiplicities for all three
operations and metrics. Do not resample 36 independent cases or attention heads.
Report percentile 95% two-sided intervals for G, E_K, G_K and J per operation.
Intervals are approximate and secondary comparisons are descriptive/unadjusted;
they do not provide simultaneous coverage of every reported quantity. No optional
stopping. If an interval spans zero, treat that claim as inconclusive rather than
positive evidence. An entirely negative interval contradicts its predicted sign.

Secondary outputs include other operations, signed V/KV restoration, interactions,
fixed-query attention and case-level G/E_K correlations. G and E_K share M_R;
correlation is not independent mechanism evidence. No extra data-driven hypothesis
or trigger is evaluated on this same batch.

Interpretations: G and E_K supported -> the specific pattern reproduces; G only
supported -> behavior reproduces without the proposed consistent K explanation;
G unsupported/contradicted -> the beneficial retrieval signal is not established.
These outcomes do not authorize automatic FlyDelta activation.

## Correctness and artifacts

Require exit 0, all 36 fixed cells and complete triplets, matching source/input
hashes, observer neutrality, identity and norm checks, finite margins reconstructed
from token log probabilities, and aligned layer/query/head/token-mask comparisons.
V-restored exported focus probabilities, entropy and top-three observations are
reported separately from behavior; they cannot prove identity of unarchived full
attention rows. Full semantic spans remain unavailable in this protocol.

Archive sealed inputs, manifest and source snapshot, binary/model checksums,
trace, full logs, exit status, CTest evidence, per-case and all-head CSVs and the
JSON/Markdown report. Keep original results intact. Validate the historical smoke
against its old trace before proceeding. Commit and push the completed sweep to
the user's fork branch after documentation and checks.

## Reproduction commands

Prepare the seal separately if the frozen input needs inspection before execution:

```bash
python3 pocs/agent/recirculation/retrieval-replication.py prepare /tmp/new-replication/frozen
pocs/agent/recirculation/run-retrieval-replication.sh \
  /path/to/Qwen3-0.6B-Q8_0.gguf /tmp/new-replication
```

The runner can also prepare an empty output directory itself. It refuses prior
run outputs and verifies an existing frozen batch instead of regenerating it.
Model and executable checksums, source snapshot, exit status and complete report
are recorded. The runtime build should use the existing ccache configuration.
