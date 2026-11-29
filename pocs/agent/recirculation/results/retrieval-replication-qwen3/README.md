# Independent retrieval replication: Qwen3 0.6B Q8_0

## Outcome

The original retrieval pattern did not reproduce under the locked support rule.
The full 36-case run and report completed with exit 0. All twelve independent
scenario triplets were retained. No layer, dose, position, cache layer, numerical
band or case was changed after the inputs were sealed.

| Primary retrieval metric | Mean | Median | Scenario-bootstrap 95% interval | Positive outside epsilon |
| --- | ---: | ---: | --- | ---: |
| G = M_R - M_0 | +0.006193 | +0.016344 | [-0.103422, +0.104015] | 6/12 |
| E_K = M_R - M_K | -0.055419 | -0.014903 | [-0.122862, +0.006995] | 4/12 |
| G_K = M_K - M_0 (secondary) | +0.061612 | +0.128048 | [-0.020643, +0.134853] | 8/12 |

Support was fixed before inference: lower interval bound > 0.0001 and at least
9/12 positive cases, independently for G and E_K. Neither primary claim passed.
The positive but small mean G is retained as observed; it is not a stable gain.
Negative mean E_K means that restoring K raised the margin on average in this
batch. Its interval still includes zero, so this is not a general harmful-K claim.
The higher K-restored mean does not establish a new policy or justify selecting
that arm as a winner on these same data.

## Four categories

| Retrieval cases | E_K positive | E_K negative |
| --- | ---: | ---: |
| G positive | 2 | 4 |
| G negative | 2 | 4 |

The common numerical band is +/-0.0001. There were no near-zero-axis cases.
All nine sign-grid cells are retained in JSON. In particular, the two cases with
positive K effect and negative G are not counted as successful Recirculation.

## Other operations and controls

Target update: mean G +0.025292 but median -0.028735, improved 5/12.
Distractor update: mean G -0.014858, improved 7/12. These are secondary results,
not configurations to optimize or different operations to promote.

The full arm exceeds the norm-matched disturbance control by +0.032180 mean
margin in retrieval, positive in 7/12; the disturbance control itself has mean
G -0.025987. This descriptive contrast does not establish improvement over baseline.
See `secondary-controls.json` for all operations. Only the predeclared G/E_K
criteria determine whether the specific retrieval signal reproduced.

J is mixed: retrieval 6 positive/6 negative, target update 8/4, distractor update
5/7. All its operation-specific intervals include zero. Exported fixed-query
V-restored focus probabilities remain identical to full treatment (max difference
0); this mechanical property does not establish a semantic interpretation of V.

## Coverage and verification

- 14 CTests passed (13 recirculation-labelled tests plus generic KV access).
- The historical 7 -> 2/write smoke has exactly the same continuation scores and
  attention observations as the original trace. It is not one of the 36 new cases.
- All new cases passed observer-neutrality, identity, actual patch-norm and
  matched query/head/token-mask checks. Raw margins reconstruct from token scores.
- 36 fixed cells, twelve scenario triplets and 576 case/head rows are archived.
- Bootstrap: 10,000 draws, seed 20261129, resampling whole scenario triplets.
- Summed cell wall time: about 22.3 minutes, including capture and validation.
  This is an instrumented diagnostic cost, not production inference overhead.
- The immutable manifest SHA256 is
  `64c55af22f7062f28a50ec481a8146956f05594e3807676dfd3c1129a30bb774`.

Attention masks cover endpoint positions, not complete semantic spans. The
intervention is at the end of the inspection/action sentence, never at the
original fact binding. New content, syntax and distances vary together; the
experiment cannot attribute non-replication to one of those factors. Related
synthetic templates and twelve scenarios limit generalization.

The observation 4/4 from the previous sample remains historical evidence, but it
is not supported as a reproducible benefit or a consistently beneficial K effect
on this batch. No automatic FlyDelta trigger, promotion or further iteration is
introduced, and no retuning is performed.

## Artifacts

- [Locked protocol](../../retrieval-replication.md), frozen inputs and seal under `frozen/`.
- [Machine-generated report](report.md), [JSON](report.json), [all case margins](report.cases.csv), [all heads](report.heads.csv).
- `trace.jsonl.gz`, `model-log.txt.gz`, `model-exit-code.txt`, `status.txt`.
- `run-identity.json`, `source.tar.gz`, build/CTest logs and historical-smoke proof.
- [Verification](verification.json) and descriptive [control contrasts](secondary-controls.json).
