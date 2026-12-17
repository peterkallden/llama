# Candidate-scale and trajectory measurement transfer

This sweep validates measurement on frozen candidate errors; no new learner is trained. None of the four pairs passes the complete predeclared ranking gate, so the conditional representation follow-up is not executed. Three pairs pass the separate descriptive upper-bound criterion. Original weights remain frozen. Fitting and calibration captures retain their prior roles. Sixteen new final values are reserved before measurement in the same eight authored families. Endpoint and continuation are separate distribution objectives.

| Scope / metric | Matched context coverage | Response rank | Geometry rank | Rotated rank | Independent ranking gate | Bound gate |
|---|---:|---:|---:|---:|---|---|
| q3-gpu-L0:endpoint | 100.0% | 0.49785620182194656 | 0.05675879445020921 | 0.48160997331520217 | False | True |
| q3-gpu-L0:continuation | 100.0% | 0.5926954920798805 | 0.11126005556265492 | 0.5754077653032426 | False | True |
| q25-gpu-L14:endpoint | 100.0% | 0.5208267763932121 | 0.5870352673328315 | 0.5350985116052613 | False | True |
| q25-gpu-L14:continuation | 100.0% | 0.6057018271811494 | 0.3727646766030899 | 0.5549610588871472 | False | False |

## Fitting-only scale design

| Scope | Five relative probe scales | Fitting compact-error basis energy |
|---|---|---:|
| q3-gpu-L0 | [0.0001, 0.00047025759481480035, 0.0022114220548100074, 0.010399380166153566, 0.04890387504500111] | 78.44% |
| q25-gpu-L14 | [0.0001, 0.0006822985562092903, 0.004655313198052817, 0.03176313473733488, 0.2167194097196473] | 80.77% |

The basis and scales were rebuilt from frozen compact candidates’ fitting errors, not chosen from final errors. The component 10th percentile and maximum whole-error ratio enter the existing generic discovery function. The 0.0001 floor is a numerical measurement limit, not a behavioral tolerance. First-probe coverage is reported rather than inferred from the grid alone.

## Final projected-error coverage

The fractions below are means of per-context projected-energy fractions, not population guarantees. Outside-span error remains a separately fitted feature.

| Scope | Arm | Mean span / total error energy | Mean projected energy below first probe | Mean projected energy above last probe |
|---|---|---:|---:|---:|
| q3-gpu-L0 | full_ridge | 2.22% | 0.28% | 0.00% |
| q3-gpu-L0 | weighted_full | 2.22% | 0.28% | 0.00% |
| q3-gpu-L0 | pca_r4 | 47.64% | 0.00% | 0.00% |
| q3-gpu-L0 | weighted_pca_r4 | 48.19% | 0.00% | 0.00% |
| q3-gpu-L0 | functional_latent_r4 | 48.12% | 0.00% | 0.00% |
| q3-gpu-L0 | pca_r8 | 5.99% | 0.02% | 0.00% |
| q3-gpu-L0 | weighted_pca_r8 | 5.99% | 0.01% | 0.00% |
| q3-gpu-L0 | functional_latent_r8 | 6.03% | 0.02% | 0.00% |
| q25-gpu-L14 | full_ridge | 1.28% | 0.01% | 0.00% |
| q25-gpu-L14 | weighted_full | 1.27% | 0.01% | 0.00% |
| q25-gpu-L14 | pca_r4 | 56.70% | 0.00% | 0.00% |
| q25-gpu-L14 | weighted_pca_r4 | 57.11% | 0.00% | 0.00% |
| q25-gpu-L14 | functional_latent_r4 | 57.11% | 0.00% | 0.00% |
| q25-gpu-L14 | pca_r8 | 3.89% | 0.00% | 0.00% |
| q25-gpu-L14 | weighted_pca_r8 | 6.53% | 0.02% | 0.00% |
| q25-gpu-L14 | functional_latent_r8 | 6.53% | 0.02% | 0.00% |

## Balance across fitting-error size budgets

The raw SVD gives larger-norm errors more covariance weight. The following input energy shares and coverage are geometric observations; they do not prove which omitted directions carry functional information.

| Scope | Rank-4 share of compact fitting error energy | Final rank-4 span energy | Final rank-8 span energy |
|---|---:|---:|---:|
| q3-gpu-L0 | 88.68% | 47.99% | 6.00% |
| q25-gpu-L14 | 89.64% | 56.97% | 5.65% |

## Predictive comparisons by frozen candidate

MAE below uses the same matched contexts as all three controls. Global and per-method ranks must not be confused: ordering eight method errors together can differ from ordering contexts for one method.

| Scope / metric | Candidate | Actual mean KL, all final | Matched | Response MAE | Geometry MAE | Response per-method rank |
|---|---|---:|---:|---:|---:|---:|
| q3-gpu-L0:endpoint | full_ridge | 0.002049001 | 16 | 0.00147748196589329 | 0.0013539080972564416 | 0.5088235294117647 |
| q3-gpu-L0:endpoint | weighted_full | 0.002038601 | 16 | 0.0014878777183374582 | 0.001363664862103949 | 0.5058823529411764 |
| q3-gpu-L0:endpoint | pca_r4 | 0.002233685 | 16 | 0.0011970671518037052 | 0.002491654417414572 | 0.40294117647058825 |
| q3-gpu-L0:endpoint | weighted_pca_r4 | 0.002302848 | 16 | 0.0018073352535098563 | 0.0026671775630954173 | 0.6323529411764706 |
| q3-gpu-L0:endpoint | functional_latent_r4 | 0.001723574 | 16 | 0.0015442623708742374 | 0.002229727104523769 | 0.5764705882352941 |
| q3-gpu-L0:endpoint | pca_r8 | 0.001890966 | 16 | 0.0010638690690777017 | 0.001241875726316996 | 0.5088235294117647 |
| q3-gpu-L0:endpoint | weighted_pca_r8 | 0.001732543 | 16 | 0.0012614360968317701 | 0.0013115702055678065 | 0.411764705882353 |
| q3-gpu-L0:endpoint | functional_latent_r8 | 0.001612058 | 16 | 0.0010836245307780457 | 0.0011621629640029979 | 0.5441176470588236 |
| q3-gpu-L0:continuation | full_ridge | 0.002073697 | 16 | 0.0006213476333588256 | 0.0009544420551395667 | 0.6323529411764706 |
| q3-gpu-L0:continuation | weighted_full | 0.002069726 | 16 | 0.000625321144394391 | 0.0009504707723751885 | 0.6323529411764706 |
| q3-gpu-L0:continuation | pca_r4 | 0.001817425 | 16 | 0.0008483894602487308 | 0.0017481403188240134 | 0.8029411764705883 |
| q3-gpu-L0:continuation | weighted_pca_r4 | 0.002089947 | 16 | 0.0007917383481256827 | 0.0018161494736407561 | 0.6411764705882352 |
| q3-gpu-L0:continuation | functional_latent_r4 | 0.002018126 | 16 | 0.0006613676809267856 | 0.001741510596114322 | 0.7088235294117646 |
| q3-gpu-L0:continuation | pca_r8 | 0.00194231 | 16 | 0.0006608527015274275 | 0.0007910486154399971 | 0.6029411764705882 |
| q3-gpu-L0:continuation | weighted_pca_r8 | 0.00234965 | 16 | 0.0009472875220635234 | 0.0010601030085092948 | 0.4382352941176471 |
| q3-gpu-L0:continuation | functional_latent_r8 | 0.00172644 | 16 | 0.0006482523792997244 | 0.00042508942062995705 | 0.4382352941176471 |
| q25-gpu-L14:endpoint | full_ridge | 0.0009243096 | 16 | 0.0006156424674471298 | 0.00039738652970649303 | 0.6264705882352941 |
| q25-gpu-L14:endpoint | weighted_full | 0.0009851894 | 16 | 0.0006745740752731116 | 0.00044439166558667663 | 0.4176470588235294 |
| q25-gpu-L14:endpoint | pca_r4 | 0.002348807 | 16 | 0.0013840252519447972 | 0.001700494566512697 | 0.44705882352941173 |
| q25-gpu-L14:endpoint | weighted_pca_r4 | 0.002177808 | 16 | 0.0012361742765449367 | 0.0017144801852664855 | 0.3764705882352941 |
| q25-gpu-L14:endpoint | functional_latent_r4 | 0.00321792 | 16 | 0.0020064173725512073 | 0.0022931817649580917 | 0.5088235294117647 |
| q25-gpu-L14:endpoint | pca_r8 | 0.0009848216 | 16 | 0.0006505913913615029 | 0.0005791210542544704 | 0.5117647058823529 |
| q25-gpu-L14:endpoint | weighted_pca_r8 | 0.0009038242 | 16 | 0.0008218297794914846 | 0.0005712886116295748 | 0.3323529411764706 |
| q25-gpu-L14:endpoint | functional_latent_r8 | 0.0009035592 | 16 | 0.0006993152417823118 | 0.0003693980561208553 | 0.3382352941176471 |
| q25-gpu-L14:continuation | full_ridge | 0.001919674 | 16 | 0.0010260742159392679 | 0.0011804233024454295 | 0.5676470588235295 |
| q25-gpu-L14:continuation | weighted_full | 0.001646113 | 16 | 0.0011675273371420402 | 0.0009069077283096942 | 0.65 |
| q25-gpu-L14:continuation | pca_r4 | 0.002668107 | 16 | 0.0013075503170006137 | 0.001569514689231754 | 0.5323529411764706 |
| q25-gpu-L14:continuation | weighted_pca_r4 | 0.002401516 | 16 | 0.001179215438020089 | 0.0011805843737645806 | 0.5294117647058824 |
| q25-gpu-L14:continuation | functional_latent_r4 | 0.002373905 | 16 | 0.0012348360800483204 | 0.0012882052290501416 | 0.4852941176470588 |
| q25-gpu-L14:continuation | pca_r8 | 0.00196486 | 16 | 0.0013926621928406517 | 0.001078465836029397 | 0.5941176470588235 |
| q25-gpu-L14:continuation | weighted_pca_r8 | 0.00191267 | 16 | 0.0011187472348761045 | 0.001031167378634614 | 0.4735294117647058 |
| q25-gpu-L14:continuation | functional_latent_r8 | 0.001983263 | 16 | 0.0011432793654935177 | 0.0010868770301810755 | 0.5264705882352941 |

## Unfitted random and mixed-direction diagnostics

These use the unchanged primary coefficients and margin. Only validation observations change; original fitting/calibration records remain byte-equivalent numeric input. They are outside the primary decision criterion and are a different error population.

| Scope / metric | Eligible contexts | Point MAE | Spearman | Upper-bound coverage |
|---|---:|---:|---:|---:|
| q3-gpu-L0:endpoint | 16/16 | 0.001168581772152656 | 0.45087976539589436 | 0.9375 |
| q3-gpu-L0:continuation | 16/16 | 0.0006280418874935095 | 0.4593108504398826 | 1.0 |
| q25-gpu-L14:endpoint | 16/16 | 0.0011049939305687799 | 0.2943548387096774 | 1.0 |
| q25-gpu-L14:continuation | 16/16 | 0.0010551025189240886 | 0.29618768328445744 | 0.875 |

## Ordering within each fixed compact budget

These diagnostics do not replace the frozen global gate. Each context supplies three pair comparisons between equally sized PCA, weighted PCA and functional latent candidates. Actual ties are reported separately.

| Scope / metric | Estimator | Rank | Correct untied | Wrong untied | Predicted ties on untied actual | Actual ties |
|---|---|---:|---:|---:|---:|---:|
| q3-gpu-L0:endpoint | response | 4 | 20 | 28 | 0 | 0 |
| q3-gpu-L0:endpoint | response | 8 | 18 | 30 | 0 | 0 |
| q3-gpu-L0:endpoint | rotated | 4 | 18 | 30 | 0 | 0 |
| q3-gpu-L0:endpoint | rotated | 8 | 22 | 26 | 0 | 0 |
| q3-gpu-L0:endpoint | geometry | 4 | 18 | 30 | 0 | 0 |
| q3-gpu-L0:endpoint | geometry | 8 | 20 | 28 | 0 | 0 |
| q3-gpu-L0:continuation | response | 4 | 26 | 22 | 0 | 0 |
| q3-gpu-L0:continuation | response | 8 | 23 | 25 | 0 | 0 |
| q3-gpu-L0:continuation | rotated | 4 | 24 | 24 | 0 | 0 |
| q3-gpu-L0:continuation | rotated | 8 | 17 | 31 | 0 | 0 |
| q3-gpu-L0:continuation | geometry | 4 | 19 | 29 | 0 | 0 |
| q3-gpu-L0:continuation | geometry | 8 | 28 | 20 | 0 | 0 |
| q25-gpu-L14:endpoint | response | 4 | 25 | 22 | 0 | 1 |
| q25-gpu-L14:endpoint | response | 8 | 21 | 24 | 0 | 3 |
| q25-gpu-L14:endpoint | rotated | 4 | 25 | 22 | 0 | 1 |
| q25-gpu-L14:endpoint | rotated | 8 | 25 | 20 | 0 | 3 |
| q25-gpu-L14:endpoint | geometry | 4 | 21 | 26 | 0 | 1 |
| q25-gpu-L14:endpoint | geometry | 8 | 21 | 24 | 0 | 3 |
| q25-gpu-L14:continuation | response | 4 | 26 | 21 | 0 | 1 |
| q25-gpu-L14:continuation | response | 8 | 27 | 18 | 0 | 3 |
| q25-gpu-L14:continuation | rotated | 4 | 24 | 23 | 0 | 1 |
| q25-gpu-L14:continuation | rotated | 8 | 22 | 23 | 0 | 3 |
| q25-gpu-L14:continuation | geometry | 4 | 29 | 18 | 0 | 1 |
| q25-gpu-L14:continuation | geometry | 8 | 23 | 22 | 0 | 3 |

## Interpretation and cost

Each context receives one boundary-state replacement; subsequent FFNs execute the original model. This does not test repeatedly applying a predictor at every future token. Per-frame logits are compared to their own unmodified reference under fixed original-reference-forced continuation. The continuation profile averages three already computed KL response curves; it does not concatenate distributions. Callback identity and final replay match all four frames exactly. The retired GPU pilot reproduces legacy numeric records exactly.

The sixteen fitting and twenty-four calibration contexts were already used in their respective roles by earlier work. Only the sixteen final values are new. All frozen learners, directions and scales precede measurement, coefficients precede calibration, margins precede final capture. The candidate population, basis and final values differ from the earlier study, so the two studies do not isolate scale as the sole causal change.

The within-span coefficient rotation tests axis-specific information while retaining the same span and per-context response curves. A valid metric sP+t(I-P) is invariant to rotations within P and can still differ from geometric error. Failure against this strict control does not refute every useful functional calibration; the registered gate remains unchanged and is not weakened after final evaluation.

Ranking requires matched coverage, minimum rank and positive paired-context bootstrap intervals against both controls. Absolute forecast MAE and context upper-bound coverage are separate. Eight method errors within a context are correlated and remain one bootstrap/calibration unit. All criteria are descriptive on authored examples, not population, backend or free-running guarantees.

Measured 112 state profiles, 448 distribution-frame profiles, 4704 callbacks and 18816 profile decode frames. Native elapsed time 3068.003 seconds; maximum serialized checkpoint 5391604 bytes. The full pipeline took 1:00:35; GNU time recorded maximum process RSS 2,180,340 KiB (original model, captures and research work included). Full timing/RSS logs are included. These costs are reference/shadow work outside normal inference.

No model weights or learner parameters are changed by this sweep. No inference bypass, production promotion or speedup is established. Complete per-step logit metrics, KL, task/continuation outcomes, numeric profiles, uncertainty margins, paired intervals, domain records and provenance accompany the JSON.
