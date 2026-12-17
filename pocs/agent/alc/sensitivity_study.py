"""Bounded reference sensitivity experiment; task fixtures stay in this driver."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
from typing import Any

import numpy as np

from conditioning import snapshot_sources, source_run
from experiment import digest, effective_rank, ridge
from functional import endpoint_choices, require_sideband_binding, run_probes
from sensitivity import fit_nonnegative_scale, prediction_error, project_error


RANK = 3
RADII = [0.001, 0.0005]
TEST_ARMS = ["mixture", "outside", "ridge", "latent"]
ARMS = ["identity"] + [f"basis_{j}_{sign}" for j in range(RANK) for sign in ("plus", "minus")] + TEST_ARMS
DIRECTIONS = [f"basis_{j}" for j in range(RANK)]


def render_case(task, options):
    kind, values = task["kind"], task["values"]
    if kind == "arithmetic":
        question = f"Compute {values[0]} + {values[1]}."
    elif kind == "copy":
        question = f"Text: {values[0]}\nWhich option copies the text exactly?"
    elif kind == "code":
        question = f"Python: x = {values[0]}; y = x * {values[1]}\nWhat is y?"
    elif kind == "maximum":
        question = f"Numbers: {values}\nWhich option is the largest number?"
    else:
        raise ValueError("unsupported experimental task")
    return f"{question}\nA: {options[0]}\nB: {options[1]}\nAnswer:"


def verify_case(case):
    task, options = case["task"], case["answers"]
    kind, values = task["kind"], task["values"]
    if kind == "arithmetic":
        expected = sum(values)
    elif kind == "copy":
        expected = values[0]
    elif kind == "code":
        expected = values[0] * values[1]
    elif kind == "maximum":
        expected = max(values)
    else:
        raise ValueError("unsupported experimental task")
    if (len(options) != 2 or options.count(expected) != 1 or case["text"] != render_case(task, options) or
            case["choices_text"] != [" A", " B"]):
        raise ValueError("invalid experimental task fixture")
    return options.index(expected)


def cases():
    specifications = [("arithmetic", [181, 7], 188, 189), ("copy", ["amber"], "amber", "amble"),
        ("code", [4, 3], 12, 11), ("maximum", [3, 8, 5], 8, 5),
        ("arithmetic", [197, 8], 205, 204), ("copy", ["cobalt"], "cobalt", "colbat"),
        ("code", [7, 4], 28, 27), ("maximum", [9, 4, 12], 12, 9)]
    result = []
    for i, (kind, values, correct, wrong) in enumerate(specifications):
        task = {"kind": kind, "values": values}
        options = [correct, wrong] if i % 2 == 0 else [wrong, correct]
        case = {"scenario": f"functional-sensitivity-{i}", "split": "validation" if i < 4 else "evaluation",
                "partition_role": "calibration" if i < 4 else "final", "task": task, "answers": options,
                "text": render_case(task, options), "choices_text": [" A", " B"]}
        verify_case(case)
        result.append(case)
    return result


def fit(training, selection, output):
    output.mkdir(parents=True, exist_ok=False)
    sources = snapshot_sources(output)
    provenance, manifest, groups = source_run(training)
    artifact_path = selection / "selected-sideband.json"
    artifact = json.loads(artifact_path.read_text())
    layer = artifact["layer"]
    require_sideband_binding(artifact, manifest, provenance["captures"]["observed"], provenance["model_sha256"], layer, "delta")
    candidate = artifact["candidates"][0]
    if candidate["prediction_target"] != "delta":
        raise ValueError("requires a residual candidate")
    rows = [r for r in groups[layer, "ffn"] if r["split"] == "train"]
    xm, ym = np.asarray(candidate["input_mean"]), np.asarray(candidate["target_mean"])
    x = (np.array([r["before"] for r in rows]) - xm) / candidate["input_scale"]
    y = np.array([r["delta"] for r in rows]) - ym
    singular_x = np.linalg.svd(x, compute_uv=False)
    _, singular_y, vt = np.linalg.svd(y, full_matrices=False)
    basis = vt[:RANK].T
    np.savez_compressed(output / "parameters.npz", basis=basis, raw=ridge(x, y), input_mean=xm, target_mean=ym,
        input_scale=candidate["input_scale"], encoder=candidate["encoder"], predictor=candidate["predictor"], decoder=candidate["decoder"])
    audit = {"schema": "alc-sensitivity-fit.v1", "manifest": manifest, "model_sha256": provenance["model_sha256"],
        "capture_sha256": provenance["captures"]["observed"], "selected_sideband_sha256": digest(artifact_path),
        "parameters_sha256": digest(output / "parameters.npz"), "layer": layer, "rank": RANK,
        "basis": "training residual PCA; no functional fitting", "training_scenarios": sorted({r["scenario"] for r in rows}),
        "training_tokens": len(rows), "input_numerical_rank": int(np.sum(singular_x > singular_x[0] * 1e-8)),
        "input_condition_number_at_cutoff": float(singular_x[0] / singular_x[singular_x > singular_x[0] * 1e-8][-1]),
        "residual_effective_rank": effective_rank(singular_y), "residual_numerical_rank": int(np.sum(singular_y > singular_y[0] * 1e-8)),
        "basis_orthogonality_error": float(np.max(np.abs(basis.T @ basis - np.eye(RANK)))),
        "basis_retained_training_energy": float(np.sum(singular_y[:RANK] ** 2) / np.sum(singular_y ** 2)),
        "sources": sources, "python_version": sys.version, "numpy_version": np.__version__}
    if any(digest(Path(__file__).parent / n) != v for n, v in sources.items()):
        raise ValueError("sensitivity sources changed during fit")
    (output / "audit.json").write_text(json.dumps(audit, indent=2, allow_nan=False) + "\n")


def register(fits, binary, output):
    output.mkdir(parents=True, exist_ok=False)
    sources = snapshot_sources(output)
    bindings = []
    for root in fits:
        audit = json.loads((root / "audit.json").read_text())
        if digest(root / "parameters.npz") != audit["parameters_sha256"]:
            raise ValueError("changed fitted parameters")
        bindings.append({"model_sha256": audit["model_sha256"], "fit_audit_sha256": digest(root / "audit.json"),
                         "parameters_sha256": audit["parameters_sha256"]})
    if len({r["model_sha256"] for r in bindings}) != len(bindings):
        raise ValueError("duplicate registered model")
    (output / "cases.jsonl").write_text("".join(json.dumps(c) + "\n" for c in cases()))
    protocol = {"schema": "alc-sensitivity-lock.v1", "fits": bindings, "rank": RANK, "relative_radii": RADII,
        "source_revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=Path(__file__).resolve().parents[3], text=True).strip(),
        "binary_sha256": digest(binary), "cases_sha256": digest(output / "cases.jsonl"), "sources": sources,
        "arm_names": ARMS, "calibration_role": "new validation partition only; four task families",
        "selection_rule": "minimum calibration scenario-macro relative absolute KL prediction error at step 0; registered radius order then method breaks ties",
        "error_floor": "max(median calibration test-arm KL, 1e-12) * 0.001, per continuation step",
        "methods": ["projected_fisher", "fisher_with_floor"], "controls": ["geometric", "rotated_fisher_with_floor"],
        "rotation_seed": 29, "probe_seed": 11, "locality_gate": "calibration mean relative Fisher Gram radius difference <= 0.25",
        "exploratory_gate": "selected method beats geometry and rotated control in final macro prediction error on both models; all contexts retained",
        "scope": "per-context reference probes; no amortized predictor, acceptance or speedup claim"}
    (output / "lock.json").write_text(json.dumps(protocol, indent=2) + "\n")


def prepare(fit_root, observed_root, lock_root, binary, output, radius):
    protocol = json.loads((lock_root / "lock.json").read_text())
    audit = json.loads((fit_root / "audit.json").read_text())
    binding = next(r for r in protocol["fits"] if r["model_sha256"] == audit["model_sha256"])
    if (digest(fit_root / "parameters.npz") != binding["parameters_sha256"] or digest(fit_root / "audit.json") != binding["fit_audit_sha256"] or
            digest(binary) != protocol["binary_sha256"] or digest(lock_root / "cases.jsonl") != protocol["cases_sha256"] or
            protocol["arm_names"] != ARMS or protocol["relative_radii"] != RADII):
        raise ValueError("changed registered sensitivity inputs")
    provenance, manifest, groups = source_run(observed_root)
    if provenance["cases_sha256"] != protocol["cases_sha256"] or provenance["model_sha256"] != audit["model_sha256"]:
        raise ValueError("sensitivity capture binding mismatch")
    for key in ("layout", "architecture", "width", "layers", "quantization", "tokenizer", "template_applied"):
        if manifest[key] != audit["manifest"][key]:
            raise ValueError("sensitivity capture layout mismatch")
    tasks = {c["scenario"]: c for c in map(json.loads, (lock_root / "cases.jsonl").read_text().splitlines())}
    endpoints = endpoint_choices(observed_root / "observed.jsonl", tasks, verify_case)
    by_case = {}
    for row in groups[audit["layer"], "ffn"]:
        by_case.setdefault(row["scenario"], []).append(row)
    if set(by_case) != set(tasks) or set(endpoints) != set(tasks):
        raise ValueError("sensitivity scenario coverage mismatch")
    p = dict(np.load(fit_root / "parameters.npz", allow_pickle=False))
    basis = p["basis"]
    metadata = {}
    probe_manifest = {"schema": "alc-functional-probes.v1", "model_path": manifest["model_path"], "model_sha256": provenance["model_sha256"],
        "architecture": manifest["architecture"], "width": manifest["width"], "patch_layer": audit["layer"] + 1,
        "horizon": 3, "scenarios": len(tasks), "arm_names": ARMS, "sensitivity_pairs_per_scenario": RANK,
        "export_sensitivity_metric": True, "sensitivity_direction_names": DIRECTIONS, "relative_radius": radius,
        "lock_sha256": digest(lock_root / "lock.json"), "source_capture_sha256": provenance["captures"]["observed"],
        "parameters_sha256": binding["parameters_sha256"], "task_metric": "four exact fixture rules, two declared labels; no free-answer claim"}
    with (output / "probes.jsonl").open("w") as stream:
        stream.write(json.dumps(probe_manifest) + "\n")
        for i, scenario in enumerate(sorted(tasks)):
            history = sorted(by_case[scenario], key=lambda r: r["position"])
            row = history[-1]
            before, after = np.array(row["before"]), np.array(row["after"])
            epsilon = radius * max(1., float(np.linalg.norm(after)))
            rng = np.random.default_rng(11 + i)
            mixture = rng.normal(size=RANK); mixture /= np.linalg.norm(mixture)
            outside = rng.normal(size=len(after)); outside -= basis @ (outside @ basis); outside /= np.linalg.norm(outside)
            xx = (before - p["input_mean"]) / p["input_scale"]
            values = {"identity": after, "mixture": after + epsilon * (basis @ mixture), "outside": after + epsilon * outside,
                "ridge": before + xx @ p["raw"] + p["target_mean"],
                "latent": before + xx @ p["encoder"] @ p["predictor"] @ p["decoder"] + p["target_mean"]}
            pairs = []
            for j in range(RANK):
                plus, minus = f"basis_{j}_plus", f"basis_{j}_minus"
                values[plus], values[minus] = after + epsilon * basis[:, j], after - epsilon * basis[:, j]
                pairs.append({"direction": DIRECTIONS[j], "plus": plus, "minus": minus, "epsilon": epsilon})
            # Match the float32 vectors actually submitted to the native patch API.
            actual_after = after.astype(np.float32).astype(float)
            metadata[scenario] = {"split": tasks[scenario]["split"], "family": tasks[scenario]["task"]["kind"], "errors": {}}
            for name in TEST_ARMS:
                error = values[name].astype(np.float32).astype(float) - actual_after
                _, remaining = project_error(basis, np.eye(RANK), error)
                metadata[scenario]["errors"][name] = {"coefficients": (error @ basis).tolist(), "squared_norm": float(error @ error),
                    "outside_squared_norm": remaining}
            stream.write(json.dumps({"scenario": scenario, "split": tasks[scenario]["split"], "text": tasks[scenario]["text"],
                "tokens": [r["token"] for r in history], "reference_after": after.tolist(), "choice_tokens": endpoints[scenario]["choice_tokens"],
                "choices_text": tasks[scenario]["choices_text"], "arms": [{"name": n, "values": values[n].tolist()} for n in ARMS],
                "sensitivity_pairs": pairs}, allow_nan=False) + "\n")
    (output / "errors.json").write_text(json.dumps(metadata, allow_nan=False) + "\n")
    return probe_manifest, endpoints


def measurements(root):
    report = json.loads((root / "report.json").read_text())
    errors = json.loads((root / "errors.json").read_text())
    metrics = {(r["scenario"], r["step"]): r for r in report["sensitivity_metrics"]}
    q, _ = np.linalg.qr(np.random.default_rng(29).normal(size=(RANK, RANK)))
    rows = []
    for r in report["comparisons"]:
        if r["arm"] not in TEST_ARMS:
            continue
        data = errors[r["scenario"]]
        error = data["errors"][r["arm"]]
        gram = np.array(metrics[r["scenario"], r["step"]]["fisher_gram"])
        c = np.array(error["coefficients"])
        rows.append({"scenario": r["scenario"], "family": data["family"], "split": r["split"], "arm": r["arm"], "step": r["step"],
            "actual": r["kl_reference_to_candidate"], "projected_fisher": max(0., float(c @ gram @ c) / 2),
            "rotated": max(0., float(c @ q @ gram @ q.T @ c) / 2), "geometric_feature": error["squared_norm"],
            "outside_feature": error["outside_squared_norm"],
            "projection_energy_fraction": max(0., 1 - error["outside_squared_norm"] / max(error["squared_norm"], 1e-30))})
    return report, rows, metrics


def summarize(output):
    waves = [measurements(output / f"radius-{i}") for i in range(len(RADII))]
    result = {"schema": "alc-sensitivity-study.v1", "radii": RADII, "candidates": [], "production_eligible": False,
        "limitation": "per-context rank-3 reference probes; eight authored contexts, four final; no learned condensation or amortized execution"}
    stability = {}
    for split in ("validation", "evaluation"):
        stability[split] = {}
        for step in range(4):
            values = []
            for (scenario, s), row in waves[0][2].items():
                if s == step and row["split"] == split:
                    a, b = np.array(row["fisher_gram"]), np.array(waves[1][2][scenario, s]["fisher_gram"])
                    values.append(float(np.linalg.norm(a - b) / max(float(np.linalg.norm(b)), 1e-20)))
            stability[split][str(step)] = {"mean_relative_gram_difference": float(np.mean(values)), "per_scenario": values}
    result["radius_stability"] = stability
    for i, (functional_report, rows, metrics) in enumerate(waves):
        tables = {}
        for step in range(4):
            calibration = [r for r in rows if r["split"] == "validation" and r["step"] == step]
            actual = np.array([r["actual"] for r in calibration])
            floor = max(float(np.median(actual)), 1e-12) * 0.001
            geo = fit_nonnegative_scale([r["geometric_feature"] for r in calibration], actual)
            outside = [r["outside_feature"] for r in calibration]
            beta = fit_nonnegative_scale(outside, actual, [r["projected_fisher"] for r in calibration])
            rotated_beta = fit_nonnegative_scale(outside, actual, [r["rotated"] for r in calibration])
            table: dict[str, Any] = {"floor": floor, "geometric_scale": geo, "outside_scale": beta, "rotated_outside_scale": rotated_beta}
            for row in (r for r in rows if r["step"] == step):
                row["predictions"] = {"projected_fisher": row["projected_fisher"], "fisher_with_floor": row["projected_fisher"] + beta * row["outside_feature"],
                    "geometric": geo * row["geometric_feature"], "rotated_fisher_with_floor": row["rotated"] + rotated_beta * row["outside_feature"]}
            for split in ("validation", "evaluation"):
                selected = [r for r in rows if r["step"] == step and r["split"] == split]
                table[split] = {}
                for method in ("projected_fisher", "fisher_with_floor", "geometric", "rotated_fisher_with_floor"):
                    per_scenario = {s: prediction_error([r["predictions"][method] for r in selected if r["scenario"] == s],
                        [r["actual"] for r in selected if r["scenario"] == s], floor) for s in sorted({r["scenario"] for r in selected})}
                    boot = np.random.default_rng(11).choice(list(per_scenario.values()), size=(2000, len(per_scenario))).mean(axis=1)
                    table[split][method] = {"relative_absolute_error": prediction_error([r["predictions"][method] for r in selected], [r["actual"] for r in selected], floor),
                        "per_scenario_error": per_scenario, "scenario_bootstrap_95ci": np.quantile(boot, [0.025, 0.975]).tolist(),
                        "by_arm": {arm: prediction_error([r["predictions"][method] for r in selected if r["arm"] == arm],
                            [r["actual"] for r in selected if r["arm"] == arm], floor) for arm in TEST_ARMS}}
            tables[str(step)] = table
        result["candidates"].append({"radius": RADII[i], "steps": tables, "measurements": rows,
            "task_scores": functional_report["scores"], "completion": functional_report["completion"],
            "max_input_gram_identity_error": max(float(np.max(np.abs(np.array(r["input_gram"]) - np.eye(RANK)))) for r in metrics.values()),
            "fisher_effective_ranks": [effective_rank(np.sqrt(np.maximum(np.linalg.eigvalsh(r["fisher_gram"]), 0))) for r in metrics.values()]})
    choice = min((c["steps"]["0"]["validation"][m]["relative_absolute_error"], i, m)
        for i, c in enumerate(result["candidates"]) for m in ("projected_fisher", "fisher_with_floor"))
    _, index, method = choice
    result["selected"] = {"radius_index": index, "radius": RADII[index], "method": method, "selection_partition": "validation/calibration only"}
    scores = result["candidates"][index]["steps"]["0"]["evaluation"]
    result["locality_gate_passed"] = stability["validation"]["0"]["mean_relative_gram_difference"] <= 0.25
    result["exploratory_gate_passed"] = result["locality_gate_passed"] and all(scores[method]["relative_absolute_error"] < scores[m]["relative_absolute_error"]
        for m in ("geometric", "rotated_fisher_with_floor"))
    result["uncertainty_note"] = "2000 seed-11 scenario bootstrap replicates; four cases per partition, descriptive and not multiple-comparison adjusted"
    (output / "study.json").write_text(json.dumps(result, indent=2, allow_nan=False) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    training = commands.add_parser("fit")
    for name in ("training", "selection", "output"):
        training.add_argument(name, type=Path)
    registration = commands.add_parser("register")
    for name in ("binary", "output"):
        registration.add_argument(name, type=Path)
    registration.add_argument("fits", type=Path, nargs="+")
    evaluation = commands.add_parser("evaluate")
    for name in ("binary", "fit", "observed", "lock", "output"):
        evaluation.add_argument(name, type=Path)
    args = parser.parse_args()
    if args.action == "fit":
        fit(args.training, args.selection, args.output)
    elif args.action == "register":
        register(args.fits, args.binary, args.output)
    else:
        args.output.mkdir(parents=True, exist_ok=False)
        for i, radius in enumerate(RADII):
            wave = args.output / f"radius-{i}"; wave.mkdir()
            manifest, endpoints = prepare(args.fit, args.observed, args.lock, args.binary, wave, radius)
            run_probes(args.binary, wave, manifest, endpoints)
        summarize(args.output)


if __name__ == "__main__":
    main()
