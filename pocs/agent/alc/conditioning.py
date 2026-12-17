"""Training/calibration-only linear solver study with a new locked functional test."""
import argparse
import json
from pathlib import Path
import shutil
import sys
from typing import Any

import numpy as np

from experiment import digest, fit_linear_dynamics, learn, load, predict_dynamics, ridge, score
from functional import endpoint_choices, require_sideband_binding, run_probes
from task_cases import answer, render, verify


ARMS = ["identity", "zero", "linear_regression", "pca_regression", "legacy_residual_latent",
        "legacy_future_state_latent", "conditioned_future_state_latent"]


from artifacts.captures import source_run
from artifacts.provenance import snapshot_sources


def arm_names(target):
    if target not in ("delta", "after"):
        raise ValueError("unsupported conditioning target")
    return ARMS[:-1] + ["conditioned_residual_latent" if target == "delta" else ARMS[-1]]


def fresh_cases(first_operand=103):
    cases = []
    for i in range(12):
        task = {"kind": ("add", "subtract", "multiply", "remainder")[i % 4], "a": first_operand + 3 * i, "b": 2 + i % 9}
        correct = answer(task)
        options = [correct, correct + 1] if (i + i // 4) % 2 == 0 else [correct - 1, correct]
        scenario = f"conditioning-{i:02}" if first_operand == 103 else f"conditioning-{first_operand}-{i:02}"
        case = {"scenario": scenario, "split": "validation" if i < 4 else "evaluation",
                "task": task, "answers": options, "choices_text": [" A", " B"], "text": render(task, options)}
        verify(case)
        cases.append(case)
    return cases


def fit_candidates(x, y, target, teacher, decoder, legacy, train_rows, cal_x, cal_y, cal_rows):
    solved, identity = fit_linear_dynamics(x, target)
    minimum, _ = fit_linear_dynamics(x, target, method="minimum_norm")
    methods = {
        "legacy_adam_200": (np.array(legacy["encoder"]), np.array(legacy["predictor"])),
        "legacy_direct_200": (np.array(legacy["direct_encoder"]), np.array(legacy["direct_predictor"])),
        "closed_form_ridge": (solved, identity),
        "minimum_norm": (minimum, identity),
    }
    scale = 1 / np.linalg.norm(teacher, axis=0)
    rescaled = ridge(x, target * scale)
    invariance = float(np.max(np.abs(cal_x @ rescaled @ (decoder / scale[:, None]) - cal_x @ solved @ decoder)))
    report: dict[str, Any] = {"methods": {}, "target_rescaling_output_max_abs_difference": invariance,
              "ridge_normal_equation_relative_residual": float(np.linalg.norm(x.T @ (x @ solved - target) + 0.01 * solved) /
                  max(float(np.linalg.norm(x.T @ target)), 1e-20))}
    for name, (encoder, predictor) in methods.items():
        report["methods"][name] = {
            "train": score(x @ encoder @ predictor @ decoder, y, train_rows, 11),
            "calibration": score(cal_x @ encoder @ predictor @ decoder, cal_y, cal_rows, 11),
            "train_latent_mse": float(((x @ encoder @ predictor - target) ** 2).mean()),
        }
    selected = min(methods, key=lambda name: (report["methods"][name]["calibration"]["scenario_macro_mse"], name))
    report["selected_method"] = selected
    return methods, report


def fit(root, output, target_key="after"):
    output.mkdir(parents=True, exist_ok=False)
    source_hashes = snapshot_sources(output)
    provenance, manifest, groups = source_run(root)
    layer = manifest["layers"][len(manifest["layers"]) // 2]
    prefix = "future-sideband" if target_key == "after" else "sideband"
    artifact_path = root / "analysis" / f"{prefix}-{layer}-ffn.json"
    artifact = json.loads(artifact_path.read_text())
    require_sideband_binding(artifact, manifest, provenance["captures"]["observed"], provenance["model_sha256"], layer, target_key)
    candidate = next(c for c in artifact["candidates"] if c["rank"] == 32 and c["seed"] == 11)
    rows = groups[layer, "ffn"]
    train = [r for r in rows if r["split"] == "train"]
    calibration = [r for r in rows if r["split"] == "calibration"]
    if len(train) < 33 or not calibration:
        raise ValueError("insufficient training/calibration data")
    xm, ym = np.array(candidate["input_mean"]), np.array(candidate["target_mean"])
    x = (np.array([r["before"] for r in train]) - xm) / candidate["input_scale"]
    y = np.array([r[target_key] for r in train]) - ym
    cal_x = (np.array([r["before"] for r in calibration]) - xm) / candidate["input_scale"]
    cal_y = np.array([r[target_key] for r in calibration]) - ym
    teacher, decoder = np.array(candidate["teacher"]), np.array(candidate["decoder"])
    target = y @ teacher
    trace = []
    reproduced_e, reproduced_p = learn(x, target, 32, 11, trace=trace)
    np.testing.assert_allclose(reproduced_e, candidate["encoder"], atol=1e-10, rtol=1e-10)
    np.testing.assert_allclose(reproduced_p, candidate["predictor"], atol=1e-10, rtol=1e-10)
    methods, report = fit_candidates(x, y, target, teacher, decoder, candidate, train, cal_x, cal_y, calibration)
    report.update({"schema": "alc-conditioning-selection.v1", "source_capture_sha256": provenance["captures"]["observed"],
        "model_sha256": provenance["model_sha256"], "source_run": str(root.resolve()), "layer": layer,
        "rank": 32, "seed": 11, "prediction_target": target_key, "selection_partitions": ["train", "calibration"],
        "ridge_penalty": 0.01, "minimum_norm_rcond": 1e-8,
        "legacy_adam_epochs": 200, "legacy_adam_learning_rate": 0.003,
        "numpy_version": np.__version__, "python_version": sys.version,
        "selection_rule": "minimum calibration scenario-macro output MSE; method name breaks ties",
        "training_scenarios": sorted({r["scenario"] for r in train}),
        "calibration_scenarios": sorted({r["scenario"] for r in calibration}),
        "legacy_training_trace": trace, "legacy_parameters_reproduced": True, "sources": source_hashes})
    chosen = dict(candidate)
    chosen["encoder"], chosen["predictor"] = [a.tolist() for a in methods[report["selected_method"]]]
    chosen["method"] = report["selected_method"]
    chosen.pop("direct_encoder", None)
    chosen.pop("direct_predictor", None)
    selected_artifact = {**artifact, "candidates": [chosen], "selection_rule": report["selection_rule"],
                         "selection_partitions": report["selection_partitions"]}
    sideband_path = output / "selected-sideband.json"
    sideband_path.write_text(json.dumps(selected_artifact, allow_nan=False) + "\n")
    report["selected_sideband_sha256"] = digest(sideband_path)
    report["oracle_training_reconstruction_mse"] = float(((target @ decoder - y) ** 2).mean())
    report["oracle_calibration_reconstruction_mse"] = float((((cal_y @ teacher) @ decoder - cal_y) ** 2).mean())
    if any(digest(Path(__file__).parent / name) != value for name, value in source_hashes.items()):
        raise ValueError("conditioning sources changed during fit")
    (output / "selection.json").write_text(json.dumps(report, indent=2, allow_nan=False) + "\n")


def lock(selections, output, first_operand=103):
    output.mkdir(parents=True, exist_ok=False)
    reports = []
    for selection in selections:
        report = json.loads((selection / "selection.json").read_text())
        if report["selection_partitions"] != ["train", "calibration"] or digest(selection / "selected-sideband.json") != report["selected_sideband_sha256"]:
            raise ValueError("invalid or changed candidate selection")
        reports.append({"model_sha256": report["model_sha256"], "selection_sha256": digest(selection / "selection.json"),
                        "sideband_sha256": report["selected_sideband_sha256"], "method": report["selected_method"]})
    targets = {json.loads((s / "selection.json").read_text()).get("prediction_target", "after") for s in selections}
    if len(targets) != 1:
        raise ValueError("mixed conditioning targets")
    target = targets.pop()
    if len({r["model_sha256"] for r in reports}) != len(reports):
        raise ValueError("duplicate model selection")
    cases_path = output / "cases.jsonl"
    cases_path.write_text("".join(json.dumps(c) + "\n" for c in fresh_cases(first_operand)))
    registration = {"schema": "alc-conditioning-lock.v1", "cases_sha256": digest(cases_path), "selections": reports,
                    "arms": arm_names(target), "prediction_target": target, "validation_scenarios": 4, "evaluation_scenarios": 8,
                    "selection_policy": "all new validation/evaluation problems; no outcome-based case selection"}
    (output / "lock.json").write_text(json.dumps(registration, indent=2) + "\n")


def prepare_conditioned(training_root, observed_root, selection_root, lock_root, output):
    registration = json.loads((lock_root / "lock.json").read_text())
    cases_path = lock_root / "cases.jsonl"
    selection = json.loads((selection_root / "selection.json").read_text())
    target = selection.get("prediction_target", "after")
    names = arm_names(target)
    entry = next(r for r in registration["selections"] if r["model_sha256"] == selection["model_sha256"])
    if (digest(cases_path) != registration["cases_sha256"] or digest(selection_root / "selection.json") != entry["selection_sha256"] or
            digest(selection_root / "selected-sideband.json") != entry["sideband_sha256"] or registration["arms"] != names or
            registration.get("prediction_target", "after") != target):
        raise ValueError("locked experiment inputs changed")
    tp, tm, training = source_run(training_root)
    op, om, observed = source_run(observed_root)
    if tp["model_sha256"] != op["model_sha256"] or op["cases_sha256"] != registration["cases_sha256"]:
        raise ValueError("training/evaluation model or case binding mismatch")
    if selection["source_capture_sha256"] != tp["captures"]["observed"]:
        raise ValueError("selection training capture mismatch")
    for key in ("layout", "architecture", "width", "layers", "quantization", "tokenizer", "template_applied"):
        if tm[key] != om[key]:
            raise ValueError("training/evaluation capture layout mismatch")
    layer = selection["layer"]
    residual = json.loads((training_root / "analysis" / f"sideband-{layer}-ffn.json").read_text())
    legacy = json.loads((training_root / "analysis" / f"future-sideband-{layer}-ffn.json").read_text())
    selected = json.loads((selection_root / "selected-sideband.json").read_text())
    for artifact, artifact_target in ((residual, "delta"), (legacy, "after"), (selected, target)):
        require_sideband_binding(artifact, tm, tp["captures"]["observed"], tp["model_sha256"], layer, artifact_target)
    rc = next(c for c in residual["candidates"] if c["rank"] == 32 and c["seed"] == 11)
    fc = next(c for c in legacy["candidates"] if c["rank"] == 32 and c["seed"] == 11)
    sc = selected["candidates"][0]
    train = [r for r in training[layer, "ffn"] if r["split"] == "train"]
    xm, ym = np.array(rc["input_mean"]), np.array(rc["target_mean"])
    x = (np.array([r["before"] for r in train]) - xm) / rc["input_scale"]
    y = np.array([r["delta"] for r in train]) - ym
    raw = ridge(x, y)
    pca = np.linalg.svd(x, full_matrices=False)[2][:32].T
    pca_fit = ridge(x @ pca, y)
    cases = {c["scenario"]: c for c in map(json.loads, cases_path.read_text().splitlines())}
    endpoints = endpoint_choices(observed_root / "observed.jsonl", cases)
    by_case = {}
    for row in observed[layer, "ffn"]:
        by_case.setdefault(row["scenario"], []).append(row)
    if set(by_case) != set(cases) or set(endpoints) != set(cases) or any(c["split"] not in ("validation", "evaluation") for c in cases.values()):
        raise ValueError("invalid locked scenario coverage")
    manifest = {"schema": "alc-functional-probes.v1", "model_path": om["model_path"], "model_sha256": op["model_sha256"],
        "architecture": om["architecture"], "width": om["width"], "patch_layer": layer + 1, "horizon": 3,
        "scenarios": len(cases), "rank": 32, "seed": 11, "arm_names": names, "sensitivity_pairs_per_scenario": 0,
        "prediction_target": target,
        "selection_lock_sha256": digest(lock_root / "lock.json"), "selection_sha256": entry["selection_sha256"],
        "source_training_capture_sha256": tp["captures"]["observed"], "source_evaluation_capture_sha256": op["captures"]["observed"],
        "cases_sha256": registration["cases_sha256"], "selected_method": selection["selected_method"]}
    with output.open("w") as stream:
        stream.write(json.dumps(manifest) + "\n")
        for scenario in sorted(cases):
            history = sorted(by_case[scenario], key=lambda r: r["position"])
            row = history[-1]
            before, after = np.array(row["before"]), np.array(row["after"])
            xx = (before - xm) / rc["input_scale"]
            values = {"identity": after, "zero": before, "linear_regression": before + xx @ raw + ym,
                "pca_regression": before + xx @ pca @ pca_fit + ym, "legacy_residual_latent": before + predict_dynamics(before, rc),
                "legacy_future_state_latent": predict_dynamics(before, fc),
                names[-1]: predict_dynamics(before, sc) + (before if target == "delta" else 0)}
            case = cases[scenario]
            verify(case)
            probe = {"scenario": scenario, "split": case["split"], "text": case["text"], "tokens": [r["token"] for r in history],
                "reference_after": after.tolist(), "choice_tokens": endpoints[scenario]["choice_tokens"], "choices_text": case["choices_text"],
                "arms": [{"name": name, "values": values[name].tolist()} for name in names], "sensitivity_pairs": []}
            stream.write(json.dumps(probe, allow_nan=False) + "\n")
    return manifest, endpoints


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    training = commands.add_parser("fit")
    training.add_argument("source_run", type=Path)
    training.add_argument("output", type=Path)
    training.add_argument("--target", choices=("delta", "after"), default="after")
    registration = commands.add_parser("lock")
    registration.add_argument("output", type=Path)
    registration.add_argument("selections", type=Path, nargs="+")
    registration.add_argument("--first-operand", type=int, default=103)
    evaluation = commands.add_parser("evaluate")
    for name in ("binary", "training_run", "observed_run", "selection", "lock", "output"):
        evaluation.add_argument(name, type=Path)
    args = parser.parse_args()
    if args.action == "fit":
        fit(args.source_run, args.output, args.target)
    elif args.action == "lock":
        lock(args.selections, args.output, args.first_operand)
    else:
        args.output.mkdir(parents=True, exist_ok=False)
        manifest, endpoints = prepare_conditioned(args.training_run, args.observed_run, args.selection, args.lock, args.output / "probes.jsonl")
        run_probes(args.binary, args.output, manifest, endpoints)


if __name__ == "__main__":
    main()
