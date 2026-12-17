# Pareto selection: implementation and measured-data replay

The general algorithm uses exact scalar dominance and inclusive configurable bounds. The measured adapter verifies context/execution compatibility, actual FP32 parameter bytes, input/output hashes and saved native summaries. Old measurements are replayed; no model is rerun and no study is overwritten. Example limits are retrospective illustrations, not default acceptance criteria.

| Study | Policy | Model/layer | Chosen representation | Bytes | Endpoint mean KL | Continuation mean KL |
|---|---|---|---|---:|---:|---:|
| condensation | example_strict | q25-gpu-L14 | weighted_pca@r8 | 110628 | 0.0015747277948215419 | 0.0026932028387774863 |
| condensation | example_strict | q3-gpu-L0 | functional_latent@r8 | 73764 | 0.001776096392184766 | 0.002359826399953886 |
| condensation | example_loose | q25-gpu-L14 | functional_latent@r4 | 61460 | 0.0033536910274384914 | 0.0028843483763012125 |
| condensation | example_loose | q3-gpu-L0 | functional_latent@r4 | 40980 | 0.0023578816076799385 | 0.002515531055081645 |
| condensation | example_infeasible | q25-gpu-L14 | none | — | — | — |
| condensation | example_infeasible | q3-gpu-L0 | none | — | — | — |
| candidate_scale | example_strict | q25-gpu-L14 | weighted_pca_r8 | 110628 | 0.0009038242460509175 | 0.0019126699768052466 |
| candidate_scale | example_strict | q3-gpu-L0 | functional_latent_r4 | 40980 | 0.001723573533006728 | 0.0020181259699128947 |
| candidate_scale | example_loose | q25-gpu-L14 | functional_latent_r4 | 61460 | 0.003217919678009019 | 0.002373905164313067 |
| candidate_scale | example_loose | q3-gpu-L0 | pca_r4 | 40980 | 0.002233685098139705 | 0.0018174249548736985 |
| candidate_scale | example_infeasible | q25-gpu-L14 | none | — | — | — |
| candidate_scale | example_infeasible | q3-gpu-L0 | none | — | — | — |

Changing a limit changes feasibility rather than a hidden scoring weight. Equally small feasible frontier alternatives are retained. The examples explicitly prioritize lower continuation mean KL among same-size candidates; identifier fallback is only the final deterministic tie rule. Mean limits do not bound every context/token; maximum metrics can be configured instead.

The selected result describes this observed candidate set and dataset. It is not independent validation or production promotion. Measurement-quality gates and frozen original weights remain unchanged.
