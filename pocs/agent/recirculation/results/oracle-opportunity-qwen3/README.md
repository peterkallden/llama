# Oracle Opportunity Test: Qwen3 findings

## Decision and scope

The full locked run completed on 2026-11-30 with model exit code 0 and a
validated report. Close the current direct residual-recirculation search for
this tested configuration. No automatic FlyDelta trigger, learning promotion,
or production activation is justified by these findings. Preserve the mechanism,
generic KV interfaces, verification contracts and historical experiments.

This is a negative research conclusion within a bounded search, not a technical
failure and not evidence that Recirculation generally lacks potential.

## Evidence

Frozen Qwen3 0.6B Q8_0, alpha 0.03, beta 1, one extra pass, CPU one-thread:
24 scenarios, three operations, two formulations per operation, 144 formulations,
72 A/B pairs and 576 candidate cells (2,304 scored arms). The four candidates
were 7 -> 2 and 11 -> 4 at the locked inspection/action-end and read anchors.
For retrieval the write anchor is the inspection sentence end, not the original
fact binding. See the [locked protocol](../../oracle-opportunity.md).

| Diagnostic | Mean margin change | Scenario-bootstrap 95% interval |
| --- | ---: | --- |
| Label-based recirculation oracle with abstention | +0.158739 | [+0.130909, +0.189841] |
| Equally budgeted norm-matched control oracle | +0.158740 | [+0.136553, +0.184370] |
| Paired oracle difference: recirculation minus control | -0.000001 | [-0.016192, +0.015872] |
| A-selected recirculation applied unchanged to B | +0.000082 | [-0.032269, +0.032404] |
| A-selected control applied unchanged to B | +0.006374 | [-0.022705, +0.033847] |
| Paired A-to-B difference: recirculation minus control | -0.006293 | [-0.041038, +0.027701] |

A-to-B recirculation outcomes were 31 positive, 31 negative and 10 near zero,
including abstentions. Of 62 pairs selected for treatment on A, 31 regressed on B.
No fixed recirculation candidate had a pointwise interval excluding zero.
All operations and individual outcomes remain in the linked reports; a positive
mean must not hide regressions or be described as an accuracy improvement.

Baseline and identity token-score differences were exactly 0. The maximum
actual treatment/control patch-norm difference was 3.814234e-7, below the locked
1e-4 tolerance. Summed cell wall time was 11,085.5 seconds (about 3 h 5 min),
not a process CPU-time measurement or a precise end-to-end runtime.

## Interpretation and limits

A label-based maximum can find favorable changes among unrelated perturbations.
The positive raw oracle ceiling therefore does not establish that the returned
deep representation transfers specifically useful information. The paired oracle
difference supplies no demonstrated advantage over the matched control here.
Rounded equality is not proof of equivalence: no equivalence margin or equivalence
test was preregistered, and the intervals admit differences in both directions.
Likewise, absence of demonstrated benefit is not proof of zero effect.

Choosing an intervention using A's answer labels did not yield a demonstrated
mean gain on B. This tests stability between formulations of the same scenario;
it does not evaluate a label-free selector on new scenarios. No generalization
claim, universal upper bound or conclusion about free-generation quality follows.
Intervals resample whole scenarios and are exploratory pointwise intervals,
without multiplicity correction. The synthetic tasks and small fixed search
limit all conclusions.

## Research direction, not an implementation plan

Pause further WHERE/WHEN/dose heuristics and large sweeps for this mechanism.
The next question should be WHAT useful information is transferred, rather than
which perturbation wins retrospectively. Keep three mechanisms distinct:

- Direct residual feedback: the mechanism tested here; no demonstrated specific,
  transferable margin benefit in this configuration.
- Iterative contextualization: a first computation informs another through an
  explicitly defined feedback function or state. Extra passes alone do not
  establish productive refinement; earlier multi-pass results were mixed.
- Information-specific feedback: a verified entity binding or relation is
  transferred, possibly with a separately trained representation or transport.
  Such an adapter would be a new experimental arm, not frozen-model evidence
  that the existing raw transfer works.

A late residual may be inappropriate input for an earlier computation that
expects another intermediate representation. This is a plausible explanation
for strong mechanical changes without specific utility, but the current
experiment does not isolate representation mismatch as the cause.

Before investing in another large CPU sweep, require a small preregistered
mechanism test with evidence of a specific advantage over norm-matched unrelated
perturbations, transfer across independent formulations and scenarios using a
selector without held-out answer labels, and per-case regression reporting.
Predefine acceptable regression risk rather than hiding it behind a positive mean.
These are gates for future research, not a new FlyDelta policy.

## Retained artifacts

- [Full report and operation breakdown](report.md)
- [Structured results, gates, hashes and selection counts](report.json)
- [Every formulation/candidate result](report.cases.csv)
- [All paired outcomes](report.pairs.csv)
- [Run identity](run-identity.json), [model exit](model-exit-code.txt),
  [preflight exit](preflight-exit-code.txt), [status](status.txt)

Manifest SHA256:
`a6180494cbb75c10bc86c6374919b2ad2d9f9440d96f3cd3e07e9df698cc6aa0`.
The report retains the trace SHA256; large raw logs and traces remain local at
`/tmp/oracle-opportunity-full` and are not versioned or durable archival storage.
No new inference or retuning was performed for this documentation sweep.
