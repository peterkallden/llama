# ADR 0008: Explicit Pareto and constrained minimum-size selection

Status: implemented offline analysis and evaluation integration; no production activation.

Use a separate generic scalar-metric algorithm for Pareto dominance and constrained selection. ALC observation adapters own metric aggregation, execution/data scope, parameter-byte accounting and artifact provenance. No task or expected-answer logic enters `pareto.py`.

Always minimize actual candidate size along with caller-defined min/max objectives. Apply inclusive caller-specified bounds, compute a separate feasible frontier and select its smallest representation. Retain all equally small feasible frontier alternatives and report explicit tie priorities plus deterministic identifier fallback. Never replace a failed constraint with an implicit closest candidate. Missing acceptance measurements do not certify a candidate, while any objective-complete Pareto point remains reportable.

The caller defines acceptable behavior and same-size priorities. No universal KL threshold, implicit weighted loss or manually chosen winner is introduced. Omitting the policy produces only a frontier. An explicit empty-limit policy requests unconstrained minimum size.

Both current evaluation drivers snapshot `--selection-policy` before capture and embed the selection report at completion. Recorded native measurements can also be replayed without model execution; policies applied in replay are labeled retrospective. Data remain separated by model/layer, cases, reference, execution and horizon. Equivalent artifacts may be aliases only with identical measured metrics and size. Identity execution is excluded from learned candidates. Stored FP32 parameter arrays, not compressed file size or theoretical factorization estimates, supply the current size observation.

Example limits are demonstrations, not adopted acceptance criteria. On the existing sixteen-case condensation evaluation, mean endpoint/continuation limits 0.002/0.003 admit minimum sizes 73,764 and 110,628 bytes for Qwen3 L0 and Qwen2.5 L14. Relaxing to 0.004/0.005 admits 40,980 and 61,460 bytes. A continuation-first same-size tie rule selects particular members of the equally small feasible frontier. These are minimum sizes among measured artifacts, not proofs of global optimal compression or independent validation of a selected winner.

Measurement-validation admission gates, frozen original weights and ordinary inference remain unchanged. Pareto reporting of measured artifacts neither trains a new weighted model nor promotes it into inference.

See [API, configuration, integration and checks](../pareto-selection.md). The replay demonstration retains both native studies' original files and provenance.
