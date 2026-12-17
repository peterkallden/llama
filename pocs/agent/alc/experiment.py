"""Offline ALC dynamics experiment. Requires NumPy; never modifies inference."""
import argparse
import hashlib
import json
from pathlib import Path

import numpy as np


from artifacts.provenance import digest
from artifacts.captures import load
from numerics.linear import ridge, fit_linear_dynamics, predict_dynamics, effective_rank, representation_stats, prediction_loss_gradients, learn


def score(prediction, actual, rows, seed):
    errors = ((prediction - actual) ** 2).mean(axis=1)
    scenarios = sorted({r["scenario"] for r in rows})
    means = np.array([errors[[r["scenario"] == s for r in rows]].mean() for s in scenarios])
    rng = np.random.default_rng(seed)
    boot = rng.choice(means, size=(1000, len(means)), replace=True).mean(axis=1)
    return {"scenario_macro_mse": float(means.mean()), "token_mse": float(errors.mean()),
            "scenario_bootstrap_95ci": np.quantile(boot, [0.025, 0.975]).tolist(),
            "scenarios": len(means), "tokens": len(rows)}


def operation_correlations(groups):
    result = []
    for layer in sorted({key[0] for key in groups}):
        left = {(r["scenario"], r["position"]): r for r in groups.get((layer, "attention"), [])}
        right = {(r["scenario"], r["position"]): r for r in groups.get((layer, "ffn"), [])}
        if set(left) != set(right):
            raise ValueError("unaligned attention/FFN observations")
        for split in ("discovery", "train", "calibration", "validation", "evaluation"):
            cosines = []
            for key, row in left.items():
                if row["split"] != split:
                    continue
                a, b = np.asarray(row["delta"]), np.asarray(right[key]["delta"])
                denom = np.linalg.norm(a) * np.linalg.norm(b)
                if denom > 1e-20:
                    cosines.append(float(a @ b / denom))
            result.append({"layer": layer, "split": split, "tokens_nonzero": len(cosines),
                           "mean_delta_cosine": float(np.mean(cosines)) if cosines else None})
    return result


def analyze(rows, dimensions, seeds, target_key="delta"):
    if target_key not in ("delta", "after"):
        raise ValueError("unsupported dynamics target")
    train = [r for r in rows if r["split"] == "train"]
    if len(train) < 3:
        raise ValueError("at least three training observations required per boundary")
    x0 = np.asarray([r["before"] for r in train])
    y0 = np.asarray([r[target_key] for r in train])
    xm, ym = x0.mean(axis=0), y0.mean(axis=0)
    scale = max(float(x0.std()), 1e-6)
    x, y = (x0 - xm) / scale, y0 - ym
    _, singular, basis = np.linalg.svd(y, full_matrices=False)
    _, _, input_basis = np.linalg.svd(x, full_matrices=False)
    report = {"training_tokens": len(train), "prediction_target": target_key, "target_effective_rank": effective_rank(singular),
              "singular_values": singular.tolist(),
              "variance_cumulative": (np.cumsum(singular ** 2) / max(float((singular ** 2).sum()), 1e-20)).tolist(),
              "experiments": [], "skipped_dimensions": []}
    if target_key == "delta":
        report["residual_effective_rank"] = report["target_effective_rank"]
    artifacts = []
    raw = ridge(x, y)
    for rank in dimensions:
        if rank > min(len(train) - 1, x.shape[1]) or singular[rank - 1] < 1e-8:
            report["skipped_dimensions"].append(rank)
            continue
        teacher = basis[:rank].T / (singular[:rank] / np.sqrt(len(train) - 1))
        target = y @ teacher
        decoder = ridge(target, y)
        for seed in seeds:
            encoder, predictor = learn(x, target, rank, seed)
            direct_encoder, direct_predictor = learn(x, y, rank, seed, readout=decoder)
            rng = np.random.default_rng(seed)
            random = rng.normal(size=(x.shape[1], rank)) / np.sqrt(rank)
            pca = input_basis[:rank].T
            random_fit = ridge(x @ random, y)
            pca_fit = ridge(x @ pca, y)
            lowrank = raw @ basis[:rank].T @ basis[:rank]
            experiment = {"rank": rank, "seed": seed, "splits": {}}
            for split in ("calibration", "validation", "evaluation"):
                selected = [r for r in rows if r["split"] == split]
                if not selected:
                    continue
                xx = (np.asarray([r["before"] for r in selected]) - xm) / scale
                yy = np.asarray([r[target_key] for r in selected])
                raw_inputs = np.asarray([r["before"] for r in selected])
                cosine = raw_inputs @ x0.T / np.maximum(np.linalg.norm(raw_inputs, axis=1)[:, None] * np.linalg.norm(x0, axis=1), 1e-12)
                predictions = {"zero": np.zeros_like(yy), "mean": np.broadcast_to(ym, yy.shape),
                    "raw_state_nearest_neighbor": y0[np.argmax(cosine, axis=1)],
                    "linear_regression": xx @ raw + ym, "output_pca_truncated_ridge": xx @ lowrank + ym,
                    "random_projection": xx @ random @ random_fit + ym,
                    "pca_regression": xx @ pca @ pca_fit + ym,
                    "matched_direct_residual": xx @ direct_encoder @ direct_predictor @ decoder + ym,
                    "linear_jepa_inspired": xx @ encoder @ predictor @ decoder + ym}
                # Only earlier positions of this exact scenario can supply reuse.
                previous = {}
                reuse = []
                for r in selected:
                    key = r["scenario"]
                    reuse.append(previous.get(key, ym))
                    previous[key] = np.asarray(r[target_key])
                predictions["last_transformation"] = np.asarray(reuse)
                z = xx @ encoder
                experiment["splits"][split] = {name: score(p, yy, selected, seed) for name, p in predictions.items()}
                experiment["splits"][split]["student_effective_rank"] = effective_rank(np.linalg.svd(z - z.mean(axis=0), compute_uv=False))
                experiment["splits"][split]["representation_diagnostics"] = {
                    "encoder": representation_stats(z), "predictor": representation_stats(z @ predictor),
                    "target": representation_stats((yy - ym) @ teacher)}
                experiment["splits"][split]["latent_prediction_mse"] = float(((z @ predictor - (yy - ym) @ teacher) ** 2).mean())
                centered = yy - ym
                reconstruction = centered @ basis[:rank].T @ basis[:rank]
                experiment["splits"][split]["pca_variance_retained"] = float(
                    1 - ((centered - reconstruction) ** 2).sum() / max(float((centered ** 2).sum()), 1e-20))
            report["experiments"].append(experiment)
            artifacts.append({"rank": rank, "seed": seed, "input_mean": xm.tolist(), "input_scale": scale,
                "target_mean": ym.tolist(), "prediction_target": target_key, "teacher": teacher.tolist(), "encoder": encoder.tolist(),
                "predictor": predictor.tolist(), "decoder": decoder.tolist()})
            if target_key == "delta":
                artifacts[-1]["residual_mean"] = ym.tolist()
            artifacts[-1].update({"direct_encoder": direct_encoder.tolist(), "direct_predictor": direct_predictor.tolist()})
    return report, artifacts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--disabled", type=Path)
    parser.add_argument("--provenance", type=Path, required=True)
    parser.add_argument("--dimensions", type=int, nargs="+", default=[32, 64, 128, 256])
    parser.add_argument("--seeds", type=int, nargs="+", default=[11, 23, 47])
    parser.add_argument("--future-layer", type=int)
    args = parser.parse_args()
    if any(d < 1 or d > 256 for d in args.dimensions):
        parser.error("dimensions must be in 1..256")
    manifest, groups, logits = load(args.capture)
    provenance = json.loads(args.provenance.read_text())
    if provenance["schema"] != "alc-run.v1" or provenance["captures"]["observed"] != digest(args.capture):
        raise ValueError("capture provenance mismatch")
    manifest["model_sha256"] = provenance["model_sha256"]
    manifest["source_revision"] = provenance["source_revision"]
    manifest["binary_sha256"] = provenance["binary_sha256"]
    manifest["cases_sha256"] = provenance["cases_sha256"]
    if manifest["disabled"] or not groups:
        raise ValueError("enabled capture required")
    report = {"schema": "alc-results.v2", "capture_sha256": digest(args.capture), "manifest": manifest,
              "analysis_source_sha256": digest(Path(__file__)),
              "numpy_version": np.__version__, "dimensions_requested": args.dimensions, "seeds": args.seeds,
              "optimizer": {"name": "Adam", "steps": 200, "learning_rate": 0.003}, "ridge_penalty": 0.01,
              "functional_approximation_evaluated": False, "production_eligible": False, "boundaries": [],
              "operation_correlations": operation_correlations(groups)}
    if args.disabled:
        if provenance["captures"]["disabled"] != digest(args.disabled):
            raise ValueError("disabled provenance mismatch")
        reference, _, ref_logits = load(args.disabled)
        if not reference["disabled"] or set(ref_logits) != set(logits):
            raise ValueError("disabled reference does not match")
        for key in ("model_path", "layout", "width", "architecture", "quantization"):
            if reference[key] != manifest[key]:
                raise ValueError("reference manifest mismatch")
        differences = []
        for scenario, (pos, values) in logits.items():
            rp, rv = ref_logits[scenario]
            if pos != rp or values.shape != rv.shape:
                raise ValueError("unaligned reference logits")
            differences.append(float(np.max(np.abs(values - rv))))
        report["observer_logit_max_abs_difference"] = max(differences)
        report["disabled_sha256"] = digest(args.disabled)
    args.output.mkdir(parents=True, exist_ok=True)
    for (layer, op), rows in sorted(groups.items()):
        # Sorting is required by the streaming reuse baseline.
        rows.sort(key=lambda r: (r["scenario"], r["position"]))
        metrics, artifacts = analyze(rows, args.dimensions, args.seeds)
        report["boundaries"].append({"layer": layer, "operation": op, **metrics})
        artifact = {"schema": "alc-linear-sideband.v1", "capture_sha256": report["capture_sha256"],
                    "manifest": manifest, "layer": layer, "operation": op, "candidates": artifacts,
                    "production_eligible": False}
        (args.output / f"sideband-{layer}-{op}.json").write_text(json.dumps(artifact, allow_nan=False) + "\n")
    if args.future_layer is not None:
        future_metrics, candidates = analyze(groups[args.future_layer, "ffn"], args.dimensions, args.seeds, target_key="after")
        report["future_state_experiment"] = {"layer": args.future_layer, "operation": "ffn", "metrics": future_metrics}
        future = {"schema": "alc-future-sideband.v1", "manifest": manifest, "capture_sha256": report["capture_sha256"],
                  "layer": args.future_layer, "operation": "ffn", "candidates": candidates, "production_eligible": False}
        (args.output / f"future-sideband-{args.future_layer}-ffn.json").write_text(json.dumps(future, allow_nan=False) + "\n")
    (args.output / "report.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")


if __name__ == "__main__":
    main()
