# Generic C++ functional calibration implementation

The module is implemented in `pocs/agent/alc/functional-calibration.h` and `.cpp` and built as `llama-alc-numerics`. The actual offline consumer is `llama-alc-calibrate`, with `calibration_study.py` adapting completed measurement waves. See the [API and numerical contract](../functional-calibration.md).

C++ functions cover data-driven scale discovery, callback-based reference measurement, orthonormal projection, signed response interpolation, nonnegative two-feature L1 fitting, context-grouped uncertainty calibration and separate ranking/bound validation. The generic implementation has no task rules, expected answers, model-specific branches or production activation.

## Historical measurement replay

These are historical scale-study measurements, not new independent efficacy evaluation. The four retired discovery contexts supply fitting observations; the four calibration contexts remain separate; eight recorded final contexts supply replay evaluation per model/layer. The archived full-ridge-error axis is conditional reference information, not an independently chosen held-out probe direction. No original model was rerun or modified for this replay.

| Condition | Response scale a | Outside scale b | Rank correlation | Absolute prediction MAE | Ranking criterion passed | Bound criterion passed |
|---|---|---|---|---|---|---|
| q25-gpu-L0 | 1.402167 | 0 | 0.885294 | 0.0053678331 | True | False |
| q25-gpu-L14 | 0.77262177 | 5.5153063e-05 | 0.935294 | 0.014478813 | True | False |
| q3-gpu-L0 | 1.0179848 | 0.018662983 | 0.726471 | 0.003997808 | True | False |
| q3-gpu-L14 | 1.2159032 | 0.00052581541 | 0.764706 | 0.011410029 | True | False |

At requested upper coverage 0.9, all four groups correctly return no finite uncertainty margin: four calibration contexts cannot supply order statistic `ceil((4 + 1) * 0.9) = 5`. Ranking validity is reported separately. These booleans mean configured replay criteria passed, not general predictive validity. Coefficient fitting is not guaranteed to reduce held-out MAE; this replay establishes the native implementation and adapter path, not an improvement over the previous research method.

## Verification

- The C++ module and CLI compile in the existing optional ALC build.
- Both scoped ALC CTests pass, including the expanded C++ functional contracts and all 22 Python tests.
- Scoped Python type checking passes.
- Nine CLI checks pass: four byte-identical repeat executions, malformed schema, negative error, empty fitting partition, input/output hardlink protection and the 16 MiB input budget.
- The C++ contracts check known softmax response, normalization/discovery, independent two-feature fits, an outlier control, context-grouped quantiles, validation isolation, ranking-only operation, undefined ranks, input domains, execution keys, callback budgets/replay and float32 range.

Full source snapshots, numeric replay inputs/outputs, provenance and logs are exported with the `alc-functional-calibration-` prefix. Existing historical artifacts are not overwritten. Original weights, the daemon, normal inference and previous model-study outputs are unchanged. No weighted condensation learner or production integration was added.
