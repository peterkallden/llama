# Independent-direction native calibration results

This is a fresh measurement study under the [locked protocol](../independent-calibration-protocol.md). Native C++ response measurement uses the original model and existing checkpoint/patch adapter. No original weights or production inference paths changed. No sensitivity-weighted learner is trained by this measurement study.

| Scope | Matched coverage | Response rank | Geometry rank | Rotated rank | Ranking criterion | Upper-bound criterion |
|---|---|---|---|---|---|---|
| q3-gpu-L0 | 100.0% | 0.7760263929618766 | -0.14516129032258063 | 0.4882697947214076 | True | True |
| q3-gpu-L14 | 100.0% | 0.750366568914956 | -0.10227272727272727 | 0.4908357771260997 | False | True |
| q25-gpu-L0 | 100.0% | 0.4189882697947213 | 0.23020527859237536 | 0.5399560117302052 | False | False |
| q25-gpu-L14 | 100.0% | 0.5436217008797654 | -0.4560117302052785 | -0.027492668621700876 | True | True |

## Interpretation

Each basis is derived only from fitting error vectors, not supplied from a final error. Discovery selects scales from observed relative error norms. The four measured directions cover only a subspace; outside-span error and unsupported amplitudes remain visible. Geometric basis energy is not functional-information coverage. The interpolation segment from zero to the first positive scale is an assumption tested through actual-error predictions, not a converged derivative claim.

The primary ranking criterion compares matched contexts against both controls and requires a positive lower endpoint of the paired-context bootstrap 90% interval. Bound coverage is a separate criterion. Lower absolute prediction MAE than geometry is not required for functional ranking. The configured gates are descriptive on sixteen authored final contexts in eight families, not population or broad agent-capability guarantees.

The response and rotated controls fit response/outside coefficients on sixteen fitting contexts only. The geometric control fits its scalar through the same numerical core. Twenty-four separate calibration contexts fit context-max underprediction margins. Coefficients and margins are verified unchanged after final evaluation. Diagnostics are excluded from primary fitting and calibration.

All callback reference checks, legacy-path golden numeric comparisons, checkpoint restores and identity endpoints must match exactly. Actual placement and KV configuration remain matched. Final continuation uses three original-reference-forced tokens, not free-running task execution. All model processes run serially; runtime includes full original FFN computation and repeated reference calls. No net speedup or amortized inference cost saving is established.

Complete profiles, task/continuation outcomes, actual versus predicted KL values, per-arm diagnostic errors, intervals, domain coverage, timing, checkpoint sizes and provenance accompany the machine-readable output. Dense random and in-span mixture diagnostics are not covered by a bound calibrated only on the two primary approximation methods. Raw midpoint discrepancy measures interpolation without the fitted scalar correction.
