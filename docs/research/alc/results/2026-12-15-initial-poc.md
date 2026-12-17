# Initial ALC experiment: 2026-12-15

Source: `893152b16974e1974b1fc47920a0433e382278ec` plus the uncommitted ALC PoC files fingerprinted in each run. Backend: NVIDIA GeForce 920MX (2 GiB), automatic GPU-layer fitting, eight CPU threads, 128-token context. Flash Attention was unavailable and the existing standard attention path was used.

## Validation

The current CUDA observer target built successfully. Four synthetic Python contract tests passed under one CTest registration; the scoped `ty` type check and changed-file text/whitespace checks passed. The earlier CPU diagnostic was deliberately terminated when GPU access was established and is not result evidence. No commit or push was performed.

Each model used 28 scenarios and 300 teacher-forced tokens across three observed layers, with 128 training token observations per boundary. Splits contain four discovery, twelve training, four calibration, four validation and four final evaluation scenarios. Ranks 32 and 64 were evaluated with seeds 11, 23 and 47. Ranks 128 and 256 were skipped because centered training sample rank is at most 127.

## Real-model results

### Qwen3 0.6B Q8_0

Disabled/observed final logits: max absolute difference **0.0** across all 28 scenario endpoints. Observed tensor readback: 11,059,200 bytes. Disabled/observed elapsed times including serialization: 29.27 / 31.33 seconds. These are single-run capture timings, not an inference speedup benchmark.

Final-evaluation scenario-macro residual MSE, fixed rank 32, averaged across the three predeclared seeds:

| Layer | Operation | Training effective rank | Linear ridge | PCA ridge | Matched direct objective | JEPA-inspired |
|---|---|---:|---:|---:|---:|---:|
| 0 | attention | 62.38 | 0.018145 | 0.019887 | 0.029684 | 0.029685 |
| 0 | ffn | 58.07 | 0.015702 | 0.014544 | 0.020125 | 0.020085 |
| 14 | attention | 2.62 | 0.03932 | 0.040771 | 0.040321 | 0.038832 |
| 14 | ffn | 36.82 | 0.1006 | 0.096757 | 0.093843 | 0.093943 |
| 26 | attention | 48.23 | 3.3686 | 3.8657 | 3.7572 | 3.7643 |
| 26 | ffn | 8.50 | 4.1873 | 4.2833 | 4.564 | 4.5814 |

Full evidence bundle: `/home/prbm/Documents/Codex/2026-12-15/du-ha/work/alc-qwen3-gpu`. Its report includes ranks 32/64, all baselines, individual seeds, split-specific scores, bootstrap intervals, spectra, latent errors and student ranks.

### Qwen2.5 1.5B Instruct Q4_K_M

Disabled/observed final logits: max absolute difference **0.0** across all 28 scenario endpoints. Observed tensor readback: 16,588,800 bytes. Disabled/observed elapsed times including serialization: 29.11 / 32.32 seconds. These are single-run capture timings, not an inference speedup benchmark.

Final-evaluation scenario-macro residual MSE, fixed rank 32, averaged across the three predeclared seeds:

| Layer | Operation | Training effective rank | Linear ridge | PCA ridge | Matched direct objective | JEPA-inspired |
|---|---|---:|---:|---:|---:|---:|
| 0 | attention | 59.70 | 0.050867 | 0.054682 | 0.087082 | 0.086836 |
| 0 | ffn | 60.84 | 0.10939 | 0.090812 | 0.11879 | 0.11878 |
| 14 | attention | 28.13 | 0.011029 | 0.011282 | 0.011041 | 0.011201 |
| 14 | ffn | 64.98 | 0.091738 | 0.089035 | 0.087336 | 0.087846 |
| 26 | attention | 10.51 | 0.11053 | 0.10564 | 0.11345 | 0.11188 |
| 26 | ffn | 1.00 | 1.0038 | 1.0671 | 7.3044 | 45.249 |

Full evidence bundle: `/home/prbm/Documents/Codex/2026-12-15/du-ha/work/alc-qwen25-gpu`. Its report includes ranks 32/64, all baselines, individual seeds, split-specific scores, bootstrap intervals, spectra, latent errors and student ranks.

## Interpretation and limits

The linear JEPA-inspired dynamics experiment shows no consistent advantage over the simpler baselines on this fixture. Qwen2.5 layer-26 FFN has effective residual rank close to one, yet its latent predictor has substantially higher held-out residual MSE than ridge regression. This is a useful adverse result; low geometric rank alone does not establish a good predictor or functional equivalence. The experiment does not isolate optimization, target whitening and representation effects sufficiently to assign a causal explanation. No hyperparameters were changed after inspecting final evaluation.

Only four final-evaluation scenarios are available. Bootstrap intervals are reported per scenario, and optimizer seeds are not additional independent tasks. These results validate an engineering platform and expose a candidate weakness; they do not establish or falsify general semantic condensation or cross-model knowledge transfer.

The zero observer logit differences concern the recorded final endpoints of reference execution. No predicted residual was injected. Downstream functional continuation, directional sensitivity, multi-token propagation, verified agent outcomes, memory peaks and net performance remain open. No approximation or learned sideband has a production loader or promotion status. The next gated slice is Phase 1b in the implementation backlog.
