# Attention read-opportunity evaluation

Twelve cases; two fixed pairs; three fixed anchors. Exploratory diagnostic mapping, without holdout selection.

| Pair / anchor | Mean gain | Median gain | Regressions | Mean vs control |
| --- | ---: | ---: | ---: | ---: |
| 7->2/write | +0.035641 | +0.038042 | 3/12 | +0.020884 |
| 7->2/read | -0.005553 | -0.008696 | 6/12 | +0.041302 |
| 7->2/late | -0.081785 | -0.115192 | 8/12 | -0.023735 |
| 11->4/write | +0.035658 | -0.017248 | 7/12 | +0.095983 |
| 11->4/read | -0.045001 | -0.048452 | 7/12 | -0.039482 |
| 11->4/late | -0.057468 | -0.037468 | 9/12 | +0.001060 |

## Paired timing differences

Intervals resample cases and are pointwise, exploratory and uncorrected for multiple comparisons.

| Comparison | Mean | Median | Bootstrap 95% interval |
| --- | ---: | ---: | --- |
| 7->2/read-minus-write | -0.041193 | -0.024004 | [-0.129043, +0.032832] |
| 7->2/read-minus-late | +0.076232 | +0.073925 | [-0.018082, +0.168559] |
| 11->4/read-minus-write | -0.080659 | -0.026182 | [-0.186479, +0.010071] |
| 11->4/read-minus-late | +0.012468 | +0.061434 | [-0.062296, +0.076412] |

## Write-position restoration at cache layer 16

Removed effect = full margin minus restored margin. This is not an explained fraction or proof of an addressing circuit.

| Pair / component | Mean removed margin effect | Positive cases | Mean write-attention difference at read |
| --- | ---: | ---: | ---: |
| 7->2/restore_k | +0.011761 | 8/12 | +0.000286 |
| 7->2/restore_v | +0.037273 | 7/12 | +0.000000 |
| 7->2/restore_both | +0.003914 | 7/12 | +0.000286 |
| 11->4/restore_k | -0.010024 | 6/12 | +0.000252 |
| 11->4/restore_v | -0.012701 | 6/12 | +0.000000 |
| 11->4/restore_both | +0.032299 | 9/12 | +0.000252 |

Summed cell wall time: 1273.0 seconds, including instrumentation and validation; not an isolated benchmark.

All per-case outcomes and per-head A-pass observations are retained in the CSV sidecars. Raw traces retain internal Pass B separately.
