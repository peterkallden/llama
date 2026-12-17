# Finite-metric condensation results

All original weights remain frozen. Compact comparisons use the same fitting contexts and identical FP32 parameter bytes within a rank. The sixteen reserved final contexts were unused by preceding measurement validation.

The fixed functional latent variant has higher endpoint mean KL than ordinary PCA in all four comparisons, but lower continuation mean KL over steps 1–3 in all four. For Qwen2.5 rank 4, the continuation difference is -0.000710885 (paired descriptive 90% interval [-0.001237743, -0.000159484]). At the same 61,460 bytes, geometric MSE is 0.01325621 versus 0.01307710, endpoint KL is 0.003353691 versus 0.002930810, and continuation KL is 0.002884348 versus 0.003595233. Forced-choice accuracy is 9/16 versus 11/16; the unchanged reference scores 9/16. This is a tradeoff between direct error, propagation and task outcomes, not an overall superiority claim.

| Scope | Arm | FP32 bytes | Geometric MSE | Mean KL step 0 | Mean KL steps 1–3 | Choice accuracy |
|---|---|---:|---:|---:|---:|---:|
| q3-gpu-L0-r4 | archived_compact | historical | — | 0.02122918 | 0.0109472 | 62.5% |
| q3-gpu-L0-r4 | archived_ridge | historical | — | 0.03964013 | 0.01950052 | 62.5% |
| q3-gpu-L0-r4 | full_ridge | 4206596 | 4.80518e-06 | 0.002713476 | 0.001996393 | 62.5% |
| q3-gpu-L0-r4 | functional_latent | 40980 | 1.41017e-05 | 0.002357882 | 0.002515531 | 62.5% |
| q3-gpu-L0-r4 | pca | 40980 | 1.398982e-05 | 0.001759951 | 0.004819695 | 62.5% |
| q3-gpu-L0-r4 | weighted_full | 4206596 | 4.805165e-06 | 0.002685393 | 0.002030424 | 62.5% |
| q3-gpu-L0-r4 | weighted_pca | 40980 | 1.410796e-05 | 0.002649353 | 0.004482528 | 62.5% |
| q3-gpu-L0-r8 | archived_compact | historical | — | 0.02122918 | 0.0109472 | 62.5% |
| q3-gpu-L0-r8 | archived_ridge | historical | — | 0.03964013 | 0.01950052 | 62.5% |
| q3-gpu-L0-r8 | full_ridge | 4206596 | 4.80518e-06 | 0.002713476 | 0.001996393 | 62.5% |
| q3-gpu-L0-r8 | functional_latent | 73764 | 5.372388e-06 | 0.001776096 | 0.002359826 | 62.5% |
| q3-gpu-L0-r8 | pca | 73764 | 5.377791e-06 | 0.00150455 | 0.002752671 | 62.5% |
| q3-gpu-L0-r8 | weighted_full | 4206596 | 4.805165e-06 | 0.002685393 | 0.002030424 | 62.5% |
| q3-gpu-L0-r8 | weighted_pca | 73764 | 5.377816e-06 | 0.001307011 | 0.002997167 | 62.5% |
| q25-gpu-L14-r4 | archived_compact | historical | — | 0.0608104 | 0.03025253 | 56.2% |
| q25-gpu-L14-r4 | archived_ridge | historical | — | 0.02942827 | 0.0248406 | 56.2% |
| q25-gpu-L14-r4 | full_ridge | 9455620 | 0.004980622 | 0.001285534 | 0.002744129 | 62.5% |
| q25-gpu-L14-r4 | functional_latent | 61460 | 0.01325621 | 0.003353691 | 0.002884348 | 56.2% |
| q25-gpu-L14-r4 | pca | 61460 | 0.0130771 | 0.00293081 | 0.003595233 | 68.8% |
| q25-gpu-L14-r4 | weighted_full | 9455620 | 0.004980431 | 0.001452819 | 0.002321074 | 62.5% |
| q25-gpu-L14-r4 | weighted_pca | 61460 | 0.01325627 | 0.003151944 | 0.002967582 | 62.5% |
| q25-gpu-L14-r8 | archived_compact | historical | — | 0.0608104 | 0.03025253 | 56.2% |
| q25-gpu-L14-r8 | archived_ridge | historical | — | 0.02942827 | 0.0248406 | 56.2% |
| q25-gpu-L14-r8 | full_ridge | 9455620 | 0.004980622 | 0.001285534 | 0.002744129 | 62.5% |
| q25-gpu-L14-r8 | functional_latent | 110628 | 0.005818656 | 0.001457241 | 0.002742801 | 62.5% |
| q25-gpu-L14-r8 | pca | 110628 | 0.005822014 | 0.001386774 | 0.002944233 | 62.5% |
| q25-gpu-L14-r8 | weighted_full | 9455620 | 0.004980431 | 0.001452819 | 0.002321074 | 62.5% |
| q25-gpu-L14-r8 | weighted_pca | 110628 | 0.005818683 | 0.001574728 | 0.002693203 | 62.5% |

## Execution cost

Native evaluation used 64 checkpoints, 256 identity endpoints and 456.264 seconds, with maximum serialized checkpoint 5391604 bytes. Response profiling was disabled. The full pipeline wall time was 15:11.23; GNU time reported maximum process RSS 1,676,740 KiB. These include original-model shadow/reference work, not an incremental production inference cost. Full timing logs accompany the artifacts.

## Matched comparisons

Differences below are candidate mean KL minus baseline mean KL. Negative values mean lower measured downstream KL at the patched endpoint. Intervals resample complete contexts; they are descriptive on sixteen authored contexts.

- q3-gpu-L0-r4, weighted_full-minus-full_ridge: -2.808316e-05; paired 90% interval [-8.424946861987543e-05, 0.0]; lower KL in 1/16 contexts.
- q3-gpu-L0-r4, weighted_pca-minus-pca: 0.0008894019; paired 90% interval [0.00016270323534965913, 0.0016827902329312216]; lower KL in 5/16 contexts.
- q3-gpu-L0-r4, functional_latent-minus-pca: 0.0005979307; paired 90% interval [4.139711051918467e-05, 0.0013011601614235698]; lower KL in 3/16 contexts.
- q3-gpu-L0-r4, weighted_full-minus-full_ridge-continuation-1to3: 3.403077e-05; paired 90% interval [0.0, 0.00010209231938965372]; lower KL in 0/16 contexts.
- q3-gpu-L0-r4, weighted_pca-minus-pca-continuation-1to3: -0.0003371678; paired 90% interval [-0.001404026840379158, 0.0004826926369895283]; lower KL in 8/16 contexts.
- q3-gpu-L0-r4, functional_latent-minus-pca-continuation-1to3: -0.002304164; paired 90% interval [-0.007763886288416201, 0.000856151434441213]; lower KL in 10/16 contexts.
- q3-gpu-L0-r8, weighted_full-minus-full_ridge: -2.808316e-05; paired 90% interval [-8.424946861987543e-05, 0.0]; lower KL in 1/16 contexts.
- q3-gpu-L0-r8, weighted_pca-minus-pca: -0.0001975386; paired 90% interval [-0.0005130673784036322, 9.769817802621439e-05]; lower KL in 8/16 contexts.
- q3-gpu-L0-r8, functional_latent-minus-pca: 0.0002715464; paired 90% interval [-4.040073028895841e-05, 0.0005995814701652657]; lower KL in 6/16 contexts.
- q3-gpu-L0-r8, weighted_full-minus-full_ridge-continuation-1to3: 3.403077e-05; paired 90% interval [0.0, 0.00010209231938965372]; lower KL in 0/16 contexts.
- q3-gpu-L0-r8, weighted_pca-minus-pca-continuation-1to3: 0.0002444961; paired 90% interval [-0.0002751372277666028, 0.0008095016684887183]; lower KL in 11/16 contexts.
- q3-gpu-L0-r8, functional_latent-minus-pca-continuation-1to3: -0.0003928442; paired 90% interval [-0.001169685691711686, 0.0001984043868015449]; lower KL in 9/16 contexts.
- q25-gpu-L14-r4, weighted_full-minus-full_ridge: 0.0001672848; paired 90% interval [-0.0004716721272556727, 0.0008362011974088681]; lower KL in 8/16 contexts.
- q25-gpu-L14-r4, weighted_pca-minus-pca: 0.0002211336; paired 90% interval [-0.0006175495099446236, 0.0012693133210308048]; lower KL in 9/16 contexts.
- q25-gpu-L14-r4, functional_latent-minus-pca: 0.0004228807; paired 90% interval [-0.0004273612316193414, 0.0013905198171174325]; lower KL in 8/16 contexts.
- q25-gpu-L14-r4, weighted_full-minus-full_ridge-continuation-1to3: -0.0004230549; paired 90% interval [-0.0008979276438878552, -4.499984533154185e-05]; lower KL in 12/16 contexts.
- q25-gpu-L14-r4, weighted_pca-minus-pca-continuation-1to3: -0.0006276512; paired 90% interval [-0.0011828153599249835, -0.00014964628854560272]; lower KL in 11/16 contexts.
- q25-gpu-L14-r4, functional_latent-minus-pca-continuation-1to3: -0.0007108846; paired 90% interval [-0.0012377430736122976, -0.00015948384709998733]; lower KL in 9/16 contexts.
- q25-gpu-L14-r8, weighted_full-minus-full_ridge: 0.0001672848; paired 90% interval [-0.0004716721272556727, 0.0008362011974088681]; lower KL in 8/16 contexts.
- q25-gpu-L14-r8, weighted_pca-minus-pca: 0.0001879536; paired 90% interval [-0.00017863648169979128, 0.0005492581629366601]; lower KL in 8/16 contexts.
- q25-gpu-L14-r8, functional_latent-minus-pca: 7.046652e-05; paired 90% interval [-0.00019754092359304868, 0.0003370267946831136]; lower KL in 6/16 contexts.
- q25-gpu-L14-r8, weighted_full-minus-full_ridge-continuation-1to3: -0.0004230549; paired 90% interval [-0.0008979276438878552, -4.499984533154185e-05]; lower KL in 12/16 contexts.
- q25-gpu-L14-r8, weighted_pca-minus-pca-continuation-1to3: -0.0002510305; paired 90% interval [-0.0006645731067838502, 0.00010881729785287738]; lower KL in 9/16 contexts.
- q25-gpu-L14-r8, functional_latent-minus-pca-continuation-1to3: -0.0002014327; paired 90% interval [-0.0005396873609909964, 9.501638853718047e-05]; lower KL in 8/16 contexts.

## Observed error-scale relation

The new learners change the error population. Whole error norms below the first positive directional probe imply that every basis component is below that probe; interpolation there uses the assumed zero anchor. This is a measurement-transfer limitation, not an established explanation of method differences.
- q3-gpu-L0-r4: ordinary PCA median relative error 0.0165821, range [0.0114019, 0.0269808]; first positive probe 0.0725125; fraction below it 100%.
- q3-gpu-L0-r8: ordinary PCA median relative error 0.0114376, range [0.00684915, 0.0165031]; first positive probe 0.0725125; fraction below it 100%.
- q25-gpu-L14-r4: ordinary PCA median relative error 0.0731537, range [0.049246, 0.124091]; first positive probe 0.136709; fraction below it 100%.
- q25-gpu-L14-r8: ordinary PCA median relative error 0.0471795, range [0.0306473, 0.106116]; first positive probe 0.136709; fraction below it 100%.

## Interpretation limits

The four- and eight-dimensional learners are compared without selecting the final winner for deployment. Teacher-code prediction under a fixed ordinary metric is equivalent to PCA regression and is counted once. The functional latent variant changes targets using each fitting context’s metric. Its numerical solver and identity reduction are checked separately.

The full dense ridge matrices are not minimal storage: sixteen fitting rows admit a sample-factor representation. The JSON reports its algebraic storage estimate separately, without treating it as a measured FP32 alternative. No compression ratio against a needlessly dense matrix is claimed.

Archived methods use different fitting data and budgets and are historical references. Geometric MSE uses state-coordinate squared error; KL measures the resulting output distribution change. Lower KL preserves reference behavior and is not automatically better task answers. Prediction effective ranks, training losses, normalization, metric weights and fitting times are in the machine-readable output.

Equal parameter counts and common numerical penalty do not make differently scaled latent coordinates equally regularized in state space. Any positive result remains a method comparison; this sweep alone cannot attribute the cause solely to preserved functional information.

The original FFN still executes in shadow validation. FP32 bytes refer to the learned replacement predictor including normalization and bias, not total original-model memory. No production speedup or total-model memory reduction is established. Three continuation steps use original-reference-forced tokens, not free-running generation. Old calibrated bounds on archived approximation errors do not transfer to these new learners. Broad model/backend generalization remains untested.
