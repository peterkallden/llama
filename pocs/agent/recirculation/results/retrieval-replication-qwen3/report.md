# Independent inspection-end retrieval replication

Frozen Qwen3 0.6B Q8_0, 7 -> 2/write, alpha .03, beta 1, cache layer 16. Twelve new matched triplets.

## Primary retrieval results

| Measure | Mean | 95% scenario bootstrap | Positive outside epsilon | Locked support rule passed |
| --- | ---: | --- | ---: | --- |
| G | +0.006193 | [-0.10342243955689649, 0.10401547859453686] | 6/12 | False |
| E_K | -0.055419 | [-0.12286220487277433, 0.006994977412006165] | 4/12 | False |

Support requires lower bound > 0.0001 and at least 9/12 positive cases for each primary measure. Both must pass for joint support.

## Operations

| Operation | G mean | G median | G positive | E_K mean | G_K mean | J mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| retrieval | +0.006193 | +0.016344 | 6/12 | -0.055419 | +0.061612 | +0.049769 |
| update | +0.025292 | -0.028735 | 5/12 | -0.011324 | +0.036616 | +0.014765 |
| distractor | -0.014858 | +0.019912 | 7/12 | -0.038312 | +0.023455 | -0.008430 |

## Four strict-sign categories and near-zero cases

| Operation | Both positive | Improved without positive K | Positive K without improvement | Neither positive | Near-zero axis |
| --- | ---: | ---: | ---: | ---: | ---: |
| retrieval | 2 | 4 | 2 | 4 | 0 |
| update | 2 | 3 | 2 | 5 | 0 |
| distractor | 3 | 4 | 1 | 4 | 0 |

The same +/-0.0001 band defines all classifications. The JSON retains all nine sign cells and every raw value. Negative G with positive E_K is not a successful intervention.

G_K = M_K - M_0 = G - E_K. Full restoration effects are not normalized or treated as an explained fraction. Attention covers fixed endpoints, not whole semantic spans.

Intervals resample complete scenario triplets. Secondary comparisons are descriptive and unadjusted. Twelve scenarios and related templates limit generalization.

All baseline/identity/norm/observer and matched query/head/mask gates must pass before interpreting the result. No parameter was retuned after evaluation.
