# Frozen context-weighted downstream comparison

All eighteen previously saved predictors were evaluated without refitting. Reference activations and sensitivity profiles were reused; only the downstream probe execution and its integrity controls ran. The same sixteen base800 contexts per model were already used for offline diagnostics, so this is measured confirmation on existing data, not a new independent generalization test. Base700 remains unused. All original model weights and production inference remain unchanged.

## Actual behavior and parameter size

Three training objectives are compared at identical bytes within each budget: geometry, scalar context weighting for endpoint KL, and scalar context weighting for mean three-token continuation KL. Full regression is a separate size reference. KL values in this report are actual measured outputs, not the earlier sensitivity forecasts.

| Model/layer | Budget | Method | Bytes | Actual endpoint mean KL | Actual continuation mean KL | Choice accuracy | Choice agreement with original | Endpoint top1 agreement |
|---|---|---|---:|---:|---:|---:|---:|---:|
| q3-gpu-L0 | full | geometry | 4206596 | 0.0031746467 | 0.00175896174 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | full | context_endpoint | 4206596 | 0.00260170459 | 0.00182677284 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | full | context_continuation | 4206596 | 0.00251436753 | 0.00159977746 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | r4 | geometry | 40980 | 0.00241639224 | 0.00201125143 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | r4 | context_endpoint | 40980 | 0.00206180114 | 0.00227555395 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | r4 | context_continuation | 40980 | 0.00328683786 | 0.00232240554 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | r8 | geometry | 73764 | 0.00337233801 | 0.0018541197 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | r8 | context_endpoint | 73764 | 0.00205323172 | 0.00213926862 | 68.75% | 100.00% | 100.00% |
| q3-gpu-L0 | r8 | context_continuation | 73764 | 0.00281713524 | 0.00221055461 | 68.75% | 100.00% | 100.00% |
| q25-gpu-L14 | full | geometry | 9455620 | 0.00117451217 | 0.00204393179 | 68.75% | 87.50% | 87.50% |
| q25-gpu-L14 | full | context_endpoint | 9455620 | 0.00102203153 | 0.00179619756 | 62.50% | 93.75% | 93.75% |
| q25-gpu-L14 | full | context_continuation | 9455620 | 0.00116789623 | 0.00184377404 | 68.75% | 87.50% | 87.50% |
| q25-gpu-L14 | r4 | geometry | 61460 | 0.00241680352 | 0.00215067041 | 68.75% | 87.50% | 87.50% |
| q25-gpu-L14 | r4 | context_endpoint | 61460 | 0.00312175063 | 0.00247334883 | 62.50% | 81.25% | 81.25% |
| q25-gpu-L14 | r4 | context_continuation | 61460 | 0.00236396159 | 0.00218642635 | 62.50% | 93.75% | 93.75% |
| q25-gpu-L14 | r8 | geometry | 110628 | 0.000773151645 | 0.00173732763 | 68.75% | 100.00% | 100.00% |
| q25-gpu-L14 | r8 | context_endpoint | 110628 | 0.001592382 | 0.00207571376 | 62.50% | 81.25% | 81.25% |
| q25-gpu-L14 | r8 | context_continuation | 110628 | 0.00113521448 | 0.00193436217 | 56.25% | 87.50% | 87.50% |

## Paired equal-budget differences

Negative KL changes indicate less distributional deviation from original execution. Each bootstrap resample retains a whole context. Intervals use 1,000 resamples, seed 113, and 5th/95th percentiles. They summarize this reused small sample; no multiplicity correction, independent-generalization guarantee, or new acceptance gate is claimed. Task outcomes and KL remain separate.

| Scope/budget | Context objective | Endpoint mean change | Endpoint relative change | Endpoint 90% mean-difference interval | Continuation mean change | Continuation relative change | Continuation 90% interval |
|---|---|---:|---:|---|---:|---:|---|
| q3-gpu-L0:full | context_endpoint | -0.000572942106 | -18.047% | [-0.001605791151430319, 0.00025463747329173186] | +6.78110995e-05 | +3.855% | [-0.00015641972477489487, 0.000288826820155917] |
| q3-gpu-L0:full | context_continuation | -0.000660279167 | -20.799% | [-0.002281773022615263, 0.0007448106622118171] | -0.000159184274 | -9.050% | [-0.0003330232946769369, 2.6391171951108658e-05] |
| q3-gpu-L0:r4 | context_endpoint | -0.000354591092 | -14.674% | [-0.0011143014328196413, 0.00041755337186753723] | +0.000264302524 | +13.141% | [-3.1727059705974536e-05, 0.0005345231589018301] |
| q3-gpu-L0:r4 | context_continuation | +0.000870445621 | +36.023% | [-1.5548207204573765e-05, 0.0018636093083098664] | +0.000311154113 | +15.471% | [0.00010614439622683824, 0.0005054825463210773] |
| q3-gpu-L0:r8 | context_endpoint | -0.00131910629 | -39.115% | [-0.0030523757240634676, 0.00023416637635072555] | +0.00028514892 | +15.379% | [-7.169822214420869e-06, 0.0005961124319395415] |
| q3-gpu-L0:r8 | context_continuation | -0.000555202775 | -16.463% | [-0.001895276353907262, 0.0007246919589750275] | +0.000356434911 | +19.224% | [-0.00012216283891768376, 0.0009263737634352297] |
| q25-gpu-L14:full | context_endpoint | -0.000152480636 | -12.982% | [-0.0004298800928256181, 0.0001095779936037576] | -0.000247734227 | -12.120% | [-0.000552676394868181, 2.104220628120769e-05] |
| q25-gpu-L14:full | context_continuation | -6.61593764e-06 | -0.563% | [-0.0002180368333077033, 0.00020717095366099423] | -0.000200157742 | -9.793% | [-0.0005364741391232237, 7.668555169886343e-05] |
| q25-gpu-L14:r4 | context_endpoint | +0.000704947117 | +29.169% | [-0.00012623423604299792, 0.001641959420116506] | +0.000322678419 | +15.004% | [2.2261958761321856e-05, 0.0006712997940546674] |
| q25-gpu-L14:r4 | context_continuation | -5.28419307e-05 | -2.186% | [-0.0007638103253076256, 0.0005591405149330338] | +3.57559408e-05 | +1.663% | [-0.00023727586624706682, 0.0002721081676207079] |
| q25-gpu-L14:r8 | context_endpoint | +0.000819230356 | +105.960% | [0.00016092271830682708, 0.0015830014907112814] | +0.000338386127 | +19.477% | [5.368409564563336e-05, 0.0006452722157961921] |
| q25-gpu-L14:r8 | context_continuation | +0.000362062833 | +46.829% | [1.0503372762064321e-06, 0.0007245709320509736] | +0.000197034541 | +11.341% | [3.110575862027249e-05, 0.0003901196924652438] |

## Measured Pareto fronts

Dominance uses actual endpoint mean KL, actual continuation mean KL and FP32 parameter bytes. No acceptance policy or selected winner is added. The first universe includes only the three current objectives at each of the three sizes. The combined universe additionally retains five old spatially weighted predictors measured on the exact same contexts; old duplicate geometric controls are excluded after exact output replay. Different candidate universes must not be conflated.

| Model/layer | Current geometric/scalar-context frontier | Combined frontier including old spatial methods |
|---|---|---|
| q25-gpu-L14 | context_continuation_r4, pca_r4, pca_r8 | pca_r8, weighted_pca_r4 |
| q3-gpu-L0 | context_continuation_full, context_endpoint_r4, context_endpoint_r8, pca_r4, pca_r8 | context_continuation_full, context_endpoint_r4, context_endpoint_r8, functional_latent_r4, functional_latent_r8, pca_r4, weighted_pca_r8 |

## Earlier forecasts versus now measured output

The original offline forecasts remain unchanged. They are compared with the same cases and frozen artifacts; no new calibrator is fitted. Forecast accuracy is diagnostic rather than a prerequisite for compression.

| Scope/budget | Method | Metric | Earlier estimated mean | Actual measured mean | Per-context MAE |
|---|---|---|---:|---:|---:|
| q3-gpu-L0:full | geometry | endpoint | 0.00156106884 | 0.0031746467 | 0.00205889918 |
| q3-gpu-L0:full | geometry | continuation | 0.00171604083 | 0.00175896174 | 0.000576380462 |
| q3-gpu-L0:full | context_endpoint | endpoint | 0.00156105581 | 0.00260170459 | 0.00134064894 |
| q3-gpu-L0:full | context_endpoint | continuation | 0.00171602247 | 0.00182677284 | 0.000515620582 |
| q3-gpu-L0:full | context_continuation | endpoint | 0.00156105923 | 0.00251436753 | 0.00110928626 |
| q3-gpu-L0:full | context_continuation | continuation | 0.00171603158 | 0.00159977746 | 0.000424308674 |
| q3-gpu-L0:r4 | geometry | endpoint | 0.00169074867 | 0.00241639224 | 0.00101922853 |
| q3-gpu-L0:r4 | geometry | continuation | 0.00185172914 | 0.00201125143 | 0.000509992888 |
| q3-gpu-L0:r4 | context_endpoint | endpoint | 0.00171269288 | 0.00206180114 | 0.000911061937 |
| q3-gpu-L0:r4 | context_endpoint | continuation | 0.00192001293 | 0.00227555395 | 0.000663322702 |
| q3-gpu-L0:r4 | context_continuation | endpoint | 0.00169684576 | 0.00328683786 | 0.00164351622 |
| q3-gpu-L0:r4 | context_continuation | continuation | 0.00186053328 | 0.00232240554 | 0.000750227478 |
| q3-gpu-L0:r8 | geometry | endpoint | 0.00156406888 | 0.00337233801 | 0.0021008917 |
| q3-gpu-L0:r8 | geometry | continuation | 0.00173224579 | 0.0018541197 | 0.000637444247 |
| q3-gpu-L0:r8 | context_endpoint | endpoint | 0.00157158875 | 0.00205323172 | 0.000991881177 |
| q3-gpu-L0:r8 | context_endpoint | continuation | 0.001733542 | 0.00213926862 | 0.000692940088 |
| q3-gpu-L0:r8 | context_continuation | endpoint | 0.00156971253 | 0.00281713524 | 0.00163786957 |
| q3-gpu-L0:r8 | context_continuation | continuation | 0.00172742601 | 0.00221055461 | 0.000900166954 |
| q25-gpu-L14:full | geometry | endpoint | 0.00171614992 | 0.00117451217 | 0.00136200963 |
| q25-gpu-L14:full | geometry | continuation | 0.00157223942 | 0.00204393179 | 0.000710676164 |
| q25-gpu-L14:full | context_endpoint | endpoint | 0.00171614917 | 0.00102203153 | 0.00111340784 |
| q25-gpu-L14:full | context_endpoint | continuation | 0.00157223743 | 0.00179619756 | 0.000578182087 |
| q25-gpu-L14:full | context_continuation | endpoint | 0.00171615065 | 0.00116789623 | 0.0012296553 |
| q25-gpu-L14:full | context_continuation | continuation | 0.00157223993 | 0.00184377404 | 0.000569682991 |
| q25-gpu-L14:r4 | geometry | endpoint | 0.00313228497 | 0.00241680352 | 0.00178716198 |
| q25-gpu-L14:r4 | geometry | continuation | 0.00244943446 | 0.00215067041 | 0.000873810913 |
| q25-gpu-L14:r4 | context_endpoint | endpoint | 0.00307655441 | 0.00312175063 | 0.00219325941 |
| q25-gpu-L14:r4 | context_endpoint | continuation | 0.0024212649 | 0.00247334883 | 0.000850927281 |
| q25-gpu-L14:r4 | context_continuation | endpoint | 0.00308148441 | 0.00236396159 | 0.00154594953 |
| q25-gpu-L14:r4 | context_continuation | continuation | 0.0022927494 | 0.00218642635 | 0.000653408581 |
| q25-gpu-L14:r8 | geometry | endpoint | 0.00181160651 | 0.000773151645 | 0.00108841254 |
| q25-gpu-L14:r8 | geometry | continuation | 0.00165654898 | 0.00173732763 | 0.000533512794 |
| q25-gpu-L14:r8 | context_endpoint | endpoint | 0.00183526775 | 0.001592382 | 0.00128200485 |
| q25-gpu-L14:r8 | context_endpoint | continuation | 0.00168843168 | 0.00207571376 | 0.000641988039 |
| q25-gpu-L14:r8 | context_continuation | endpoint | 0.00180787544 | 0.00113521448 | 0.000828063366 |
| q25-gpu-L14:r8 | context_continuation | continuation | 0.00164359958 | 0.00193436217 | 0.000651740089 |

## Integrity and scope

Measured 32 model-context pairs and 1280 candidate/token comparisons, with 32 checkpoint checks and 32 replay checks. Sensitivity profiles collected: 0. Original identity and every geometric full/rank4/rank8 comparison at all four steps exactly reproduce cached native records. New native elapsed time sums to 255.296s; full pipeline elapsed time is 339.256s. GNU time logs include peak process RSS and model/reference work, not a deployed estimator's inference overhead.

Both serial GPU runs use the existing native probe binary, automatic fitting, eight CPU threads, context 128 and F16 KV. Project shared-library hashes match the previous balanced sweep and are rechecked. Sources, binaries, model files, frozen learner artifacts, parent study/lock files, reused captures and cases are bound and checked. New harness type checking passes; no C++ change or rebuild was needed. Measured Pareto replay reproduces the saved current-candidate report.

Each context receives one boundary replacement, followed by original-model FFNs under original-reference-forced continuation. This does not measure free-running dialogue, repeated bypass at every token, new agent capabilities, or general behavior preservation on other tasks/models/backends. The reference task accuracy is recorded with each method in the JSON. Lower KL preserves original output distributions; task accuracy can move differently. All measured logit errors, maxima, top-token metrics and per-step outcomes are retained in native reports.
