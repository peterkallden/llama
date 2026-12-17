# Observation, artifact and evaluation contracts

## Capture

`alc-observations.v1` is JSONL: one manifest, observations and final-scenario logits, then one completion marker. Missing completion invalidates the run. Layout `qwen2-qwen3-single-token-reference.v1` requires dense Qwen2/Qwen3, contiguous F32 residuals, exclusive sequence zero and one teacher-forced token per decode. Capture three layers distributed over depth, excluding the last layer's output pruning. Maximums are 128 scenarios, 64 tokens per scenario, 16 KiB per input line and model width 65,536. A separate cumulative 64 MiB tensor-readback budget aborts oversized runs before the next allocation/read. Serialized before/after/delta vectors and final logits add disk overhead; this budget is not a bound on JSON file size. This is a local research tool, not a remote input service.

Each observation contains scenario, split, sequence, absolute position, current token, layer, operation, before/after/delta and norm/cosine diagnostics. The exact context is the scenario prefix in the fingerprinted cases. The manifest declares architecture, dimensions, tensor-layout revision, quantization, tokenizer metadata, raw-text/no-template mode and reference status. The complete model-file SHA-256 binds weights, tokenizer and embedded templates in the runner provenance; model path alone is insufficient identity. The runner verifies the model hash again after capture. Protect observation files as model-derived data; the supplied public-style fixture contains no private user corpus.

The selected attention boundary is an ADD. Reject output/input storage aliasing because the allocator may reuse ADD buffers. Callback tensors are read only while live and copied into owned vectors. Stored pointers never outlive a synchronized decode. Allocation/type/layout errors abort admission of the capture.

## Data separation

The fixture has 28 manually distinct scenario IDs: four discovery, twelve training, four calibration, four validation and four final evaluation. It is an engineering fixture, not a representative benchmark. Token observations are correlated and are never treated as independent tasks. Future paraphrases and variants of the same underlying problem must share a scenario-group split; an ID naming convention alone cannot prove semantic independence.

Discovery data is reserved; only `train` rows fit normalization, SVD, teacher, student, decoder or regression. Calibration/validation/evaluation are reported separately. No automatic hyperparameter selection, promotion or refitting uses any of them. Latent dimensions are 32/64/128/256 and seeds 11/23/47; unavailable sample-rank dimensions are explicitly skipped. Pre-register new tasks and freeze final evaluation before comparing new architecture choices.

## Baselines and observables

Compare zero residual (original input unchanged), training mean, raw-state cosine nearest-neighbor reuse, raw linear regression, reduced-rank regression, random-projected regression, PCA-projected regression, previous transformation of the same scenario/boundary, the linear JEPA-inspired model, and a matched direct-residual objective. Every learned baseline is fitted on training data only. Reuse starts from the training mean and only consumes earlier observations of its own scenario; it is an oracle-history diagnostic because prior reference transformations are available in the offline stream, not a free execution optimization.

Report residual singular spectra, effective rank, latent prediction error, student effective rank and original-space residual MSE. Report both token-weighted and scenario-macro error, plus a 1,000-resample scenario-bootstrap interval. Four final scenarios give very weak uncertainty estimates; multiple optimizer seeds do not increase the number of independent tasks. No significance or generalization claim should be based on this fixture alone.

Disabled/observed final logits measure observer perturbation, not approximation quality. Record maximum absolute difference, and inspect any nonzero change rather than silently accepting it. The separate [Phase 1b continuation experiment](functional-protocol.md) implements full-logit KL, top-k/token agreement, forced-choice arithmetic outcomes and directional sensitivity for predicted FFN outputs. Cross-operation residual cosine is reported separately for aligned attention/FFN deltas. These additional measurements are not inferred from residual MSE or from the historical Phase 1a results.

The completion timing includes serialization and is not a tokens/sec benchmark. GPU/CPU memory peaks, per-token readback, synchronization, predictor cost, rejected work and net speedup need dedicated instrumented measurements with equivalent warmup/batching/cache conditions. No production performance claim is made by this harness.

## Artifacts and lifecycle

`alc-run.v1` provenance includes model, binary, case and experiment-source hashes, base Git revision, source diff and exact commands. Preserve it together with captures, logs, result report and sideband matrices. `alc-linear-sideband.v1` stores the capture hash, layout/model manifest, layer/operation, rank/seed, input/residual means, scaling, teacher, learned encoder/predictor and diagnostic decoder. Artifacts remain experimental (`production_eligible=false`). They have no inference loader or promotion path; the provenance bundle is mandatory for comparing them across runs.

Future persistent registries must bind encoder/predictor versions, full model/tokenizer/template identities, quantization, exact capture boundary, data split identities and validator revisions. Publish new immutable versions at request boundaries. Never update an encoder midway through a request or learn solely from approximated trajectories. Modes A (statistical), B (sideband learning), and C (independent transfer/distillation) must remain explicit.

Promotion requires independent held-out functional quality, compatibility, bounded risk and a working reference fallback. An execution optimization additionally needs net wall-clock benefit. Cross-model transfer additionally needs a teacher-disabled student test. Current artifacts meet none of these promotion criteria.
