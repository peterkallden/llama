# Generic functional response calibration

Status: implemented numerical module with an opt-in native research measurement adapter. This is not a production inference policy or a sensitivity-weighted condensation learner. Original model weights remain frozen.

The implementation lives in `pocs/agent/alc/functional-calibration.h` and `.cpp`. `calibration.cpp` supplies the model-free `llama-alc-calibrate` executable. `calibration_study.py` adapts completed scale-study records to its numeric input. Task identities and answer labels do not enter the numerical module.

## Responsibilities

The numerical library owns scale discovery, response measurement through a callback, orthonormal projection, interpolation, two-coefficient calibration, a separate uncertainty margin and evaluation statistics. The caller owns model identity, checkpoint restoration, source data partitioning, basis discovery and experimental thresholds. No runtime, model store, task router or automatic activation path is added.

The opaque profile `key` must identify compatible model weights, layer/boundary layout, basis-generation protocol, quantization, backend, attention and KV settings. The adapter checks these properties and supplies a key. The mathematical implementation only checks key equality and numeric compatibility; it does not branch on model names or tasks. Different contexts may have different measured curves under the same protocol. Calibration provenance must also bind the candidate/error population: changing the predictor or its error scale does not inherit an older validation result merely because the reference model and basis match. The transfer study includes frozen candidate hashes in the protocol-derived identity.

## API

```cpp
std::vector<double> alc::discover_scales(
    const std::vector<alc::error_norm_observation> & observations,
    const alc::scale_discovery_config & config);

alc::response_profile alc::measure_profile(
    const alc::reference_runner & run,
    const std::string & key,
    const std::vector<float> & state,
    const std::vector<std::vector<double>> & basis,
    const alc::measurement_config & config);

alc::projected_error alc::project_error(
    const std::vector<std::vector<double>> & basis,
    const std::vector<float> & error);

alc::functional_calibration alc::calibrate(
    const std::vector<alc::calibration_context> & fitting,
    const std::vector<alc::calibration_context> & calibration,
    const std::vector<alc::calibration_context> & validation,
    const alc::calibration_config & config);

alc::impact_estimate alc::estimate_impact(
    const alc::response_profile & profile,
    const alc::projected_error & error,
    const alc::functional_calibration & calibration);
```

`calibrate` receives already measured numerical observations. It does not itself execute a model. This keeps checkpoint/execution adapters outside the fitter and allows replay of existing reference measurements.

## Discovery and measurement

On a discovery partition, provide finite state and approximation-error norms. The relative error is `r = error_norm / state_norm`, which is also the RMS ratio for equal-width states. `discover_scales` generates a logarithmic grid from the smallest/largest positive observed ratios, expands its extent by the configured factor, and clips it to caller-specified numerical limits. Those limits are measurement limits, not accepted behavioral error. All-zero error observations require no invented perturbation range and are rejected by discovery.

Provide a separate training-derived or independently generated orthonormal basis, with one direction per vector. Do not select a probe axis from the later held-out approximation error. A basis is supplied rather than learned by this module; existing matrix/basis discovery tools remain responsible for choosing it.

For each direction `v`, `measure_profile` evaluates states `x +/- alpha * ||x|| * v`. The callback must restore the same immutable prefix/checkpoint on every call and return finite logits for that same boundary replacement. The library reuses the existing distribution-comparison primitive, measures `KL(reference || candidate)`, records the actually submitted float32 half-displacement norm and checks centering/radius error. Reference logits must repeat exactly after the measurement. This repeat check does not replace the adapter's per-call checkpoint validation.

The preflight evaluation budget is `2 + 2 * rank * scale_count`: reference, signed probes and reference replay. Non-finite values, unresolvable/asymmetric perturbations, dependent basis vectors and float32 overflow are rejected. There are no native model calls when the declared budget is too small.

Profiles keep separate positive and negative KL responses. Interpolation is piecewise linear in squared absolute displacement, with an exact zero-response anchor. It never extrapolates beyond a measured direction's largest amplitude. The segment between zero and the first probe is an interpolation assumption, not proof of derivative stability. Independent fitting/calibration/validation observations must expose approximation error in that segment and elsewhere. Nonlinear finite response does not require sensitivity energy to be constant over the whole grid.

## Multiple distribution frames

`measure_profiles(trajectory_runner, frames, key, state, basis, config)` shares the same signed perturbations and float32 centering/radius checks across one to four caller-defined distribution frames. Each callback returns `vector<vector<float>>`; every frame has its own categorical normalization and KL against its corresponding reference frame. The final reference replay must match every frame exactly. The callback count remains `2 + 2 * rank * scale_count`, while the caller reports work per callback separately.

The original `measure_profile` is a one-frame wrapper. The native adapter opts in with `profile_horizon`; its default is zero. It restores the same sequence checkpoint, replaces the same state and follows the original reference token sequence. Additional records identify steps explicitly as `trajectory_response_profile`. A metric using individual frames or an aggregate must bind that meaning in its opaque calibration key; the adapter owns metric compatibility.

The [measurement-transfer protocol](measurement-transfer-protocol.md) keeps endpoint KL and mean continuation KL separate. It averages already computed divergences, never logits from separate timesteps into a single softmax. This extension supplies an observation primitive, not a task-specific objective or automatic production acceptance rule.

## Fitting and uncertainty

The signed displacement convention is `e = approximate_state - reference_state`. This is the state actually added to the reference boundary, rather than the opposite-sign reconstruction error sometimes used for squared losses. The existing replay adapter uses this displacement convention.

For coefficients `c_i` in the supplied orthonormal basis and residual error `e_perp`, the raw curve contribution is:

```text
response(e) = sum_i interpolate(sign(c_i), abs(c_i))
prediction(e) = a * response(e) + b * ||e_perp||^2
```

`a` and `b` are nonnegative and fitted only on the fitting partition by minimizing summed absolute KL prediction error. The bounded two-feature solver tests axis solutions and well-conditioned residual-line intersections after feature normalization. Collinear features do not imply uniquely identifiable coefficients. Curves and the two-coefficient correction are hypotheses to validate, not guaranteed improvements. Additive directions can miss interactions.

On the separate calibration partition, compute `actual_kl - prediction` for every observed error and retain the maximum per context. This prevents two correlated approximation methods in one context from being counted as two independent contexts. For `m` eligible contexts and requested coverage `p`, the margin uses the ordered context score at `ceil((m + 1) * p)`, clipped below at zero. If that index exceeds `m`, no finite calibrated margin is returned. For example, four calibration contexts cannot supply this margin for a target of 90%; at least nine eligible contexts are required by the order-statistic rule.

The proposed upper estimate is `prediction + margin`. Statistical coverage relies on representative/exchangeable independent contexts and a frozen protocol; it is not a per-input guarantee or a guarantee under execution/distribution shift. A context outside the configured domain is excluded as a whole, with context coverage reported separately. Fitting cannot use validation outcomes, and validation cannot change coefficients or the margin.

## Validation and return values

The validation report includes eligible/total context counts, observation count, context coverage, absolute prediction MAE, tie-aware Spearman correlation and context-level upper-bound coverage. Undefined rank correlation remains absent. Zero or constant signals do not manufacture a ranking result.

- `ranking_valid`: the configured minimum context count, context coverage and rank-correlation criteria passed.
- `magnitude_valid`: the configured minimum context count, context coverage and upper-bound coverage criteria passed, with an available calibration margin. This is a bound-coverage criterion, not a claim that point-prediction MAE is small or lower than another method.

`estimate_impact` returns a ranking score only when ranking validation passed. It returns `predicted_kl` and `upper_kl` only when magnitude validation passed. If neither passed, the estimates remain absent. A measured score is not silently promoted into an absolute KL claim.

The function rejects mismatched execution/basis keys, excessive relative error, excessive outside-span fraction and amplitudes beyond measured curves. It also declines a positive feature that was entirely absent from fitting. Malformed or non-finite numeric inputs throw `std::invalid_argument`; unsupported but well-formed observations return an absent estimate and an explanatory reason. The domain flag is true only for compatible supported input when at least one validation criterion passed.

The application chooses a behavioral tolerance separately. This module does not contain a universal acceptable KL threshold, select a compression budget or activate an approximation. Rank and magnitude are separate because useful functional ordering need not imply accurate absolute prediction.

## Executable and existing-data adapter

Build with the existing opt-in `LLAMA_ALC_POC` option:

```sh
cmake --build build-merge --target llama-alc-calibrate test-agent-alc-functional -j 8
build-merge/bin/llama-alc-calibrate input.json output.json
```

The input schema is `alc-functional-calibration-input.v1`, with `config`, `fitting`, `calibration` and `validation`. Each partition is an array of contexts. Each context has `profile: {key, state_norm, curves}` and `errors: [{coefficients, outside_squared, actual_kl}]`. Each curve has `amplitudes`, `positive_kl` and `negative_kl`. Absolute amplitudes and coefficients use the same state-space units. Required config fields are `max_relative_error`, `max_outside_fraction`, `target_upper_coverage`, `minimum_context_coverage`, `minimum_rank_correlation` and `minimum_validation_contexts`. Optional `max_fit_observations` defaults to 256 and is reflected in the output configuration.

The adapter command is:

```sh
python3 pocs/agent/alc/calibration_study.py \
  build-merge/bin/llama-alc-calibrate STUDY_DIRECTORY LOCK_DIRECTORY NEW_OUTPUT_DIRECTORY
```

It uses the registered primary configurations/layers, not hardcoded model names. Retired discovery contexts supply fitting observations, calibration contexts supply uncertainty scores, and the final partition supplies evaluation. Numeric projections and measured KL are passed to C++; context IDs remain only in adapter provenance. Completed wave checks, actual execution metadata, source snapshots, input/output hashes and commands are retained. Historical replay is explicitly not a fresh efficacy experiment and does not establish independent-direction validity when the archived profiles used the supplied ridge-error direction.

## Native reference adapter and independent study

`llama-alc-functional` accepts the opt-in manifest field `measure_response_profile: true` with `state_seq` checkpoints. Each probe supplies `response_profile: {key, basis}`. The adapter restores the immutable prefix before every signed perturbation, verifies the captured source state and requires exact original logits for the unmodified state. The callback and ordinary approximation arms share the existing boundary replacement path. Normal experiments leave this option disabled.

The manifest declares `profile_rank`, `profile_scales` and `profile_max_evaluations`; these are bounded before model execution. Four directions and five scales require 42 reference executions per context. Exported `response_profile` records contain signed curves, actual approximation KL, projected error coefficients, outside-span energy and reference checks. `functional.py` validates these records against ordinary comparison records. Float and double projection overloads support caller-owned numeric errors without embedding model or task identities in the library.

`calibration_validation.py` implements the [independent calibration protocol](independent-calibration-protocol.md). Discovery selects scales; separate fitting contexts supply the error basis and coefficients; calibration contexts supply margins; evaluation is captured only after all corresponding locks exist. Original model hashes, executed source snapshots, binaries, probes and measurements are retained. The final gate compares matched-context rankings against geometric and rotated-direction controls using a paired context bootstrap. This experimental comparison is deliberately stronger than the numerical core's single-estimator validity flag.

```sh
python3 pocs/agent/alc/calibration_validation.py \
  build-merge/bin PREVIOUS_SCALE_LOCK_DIRECTORY NEW_OUTPUT_DIRECTORY
```

This research runner has fixed experimental fixtures in `calibration_cases.py`. Its task generators and task scoring remain outside the C++ numerical module. Three reference-forced continuation steps measure propagation; they do not establish free-running agent performance. Passing a measurement criterion authorizes a subsequent research comparison, never production activation.

## Verification scope

The existing C++ functional test target exercises logarithmic scale discovery and scale invariance, model-free callback measurement against a closed-form softmax calculation, repeat/budget checks, float32 limits, orthonormal projection, signed interpolation, known two-feature fits, an outlier control, context-grouped quantiles, validation isolation, ranking-only operation, undefined ranks, execution-key mismatch and unsupported/invalid inputs. Python tests keep their existing registration. Real-model measurement replay checks the C++ adapter path without another model run. It does not demonstrate a newly learned compressed representation or production benefit.
