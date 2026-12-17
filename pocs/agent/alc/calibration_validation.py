"""Locked independent-direction reference study; numerical learning stays in C++."""
import argparse
import copy
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

import numpy as np

from calibration_cases import fixtures, verify
from conditioning import snapshot_sources
from experiment import digest
from functional import endpoint_choices, run_probes
from scale_study import capture_rows, predictor
from sensitivity import rank_correlation


LAYERS = [0, 14]
PRIMARY_ERRORS = ["ridge", "compact"]
ARMS = ["identity", *PRIMARY_ERRORS, "dense_random", "inspan_mixture", "curve_midpoint"]
METHODS = ["response", "rotated", "geometry"]


from evaluation.impact import radial_profile
from artifacts.provenance import write
from artifacts.captures import read_reference_capture


def seed(identity):
    return int.from_bytes(hashlib.sha256(identity.encode()).digest()[:8], "little")


def register(args):
    args.output.mkdir(parents=True, exist_ok=False)
    sources = snapshot_sources(args.output)
    old = json.loads((args.previous_lock / "lock.json").read_text())
    configs = [c for c in old["configs"] if c["primary"]]
    for config in configs:
        if digest(Path(config["model"])) != config["model_sha256"]:
            raise ValueError("registered reference model changed")
    for role, cases in fixtures().items():
        (args.output / f"{role}-cases.jsonl").write_text("".join(json.dumps(c) + "\n" for c in cases))
    scope = {"schema": "alc-independent-calibration-protocol.v1", "configs": configs, "layers": LAYERS,
        "sources": sources, "binaries": {name: {"path": str((args.bin / name).resolve()), "sha256": digest(args.bin / name)}
            for name in ("llama-alc-observe", "llama-alc-functional", "llama-alc-calibrate")},
        "cases": {role: digest(args.output / f"{role}-cases.jsonl") for role in fixtures()},
        "fits": {c["tag"]: {"parameters_sha256": digest(Path(c["fit"]) / "parameters.npz"),
            "audit_sha256": digest(Path(c["fit"]) / "audit.json")} for c in configs},
        "basis": "top four right singular vectors of uncentered fitting-only actual ridge/compact errors; sign-canonicalized",
        "rank": 4, "profile_evaluations": 42, "native_profile_budget": 66,
        "discovery": {"count": 5, "expansion": 1.5, "minimum": 0.005, "maximum": 1.0},
        "calibration_config": {"max_outside_fraction": 1, "target_upper_coverage": 0.9,
            "minimum_context_coverage": 0.8, "minimum_rank_correlation": 0.5, "minimum_validation_contexts": 12},
        "primary_errors": PRIMARY_ERRORS, "diagnostic_errors": ARMS[3:], "methods": METHODS,
        "ranking_gate": "coverage >=0.8, Spearman >=0.5, Spearman greater than geometry and rotated controls; positive paired context-bootstrap 90% lower bound against both controls",
        "bound_gate": "reported separately: context upper coverage >=0.9 and domain coverage >=0.8; does not gate ranking-only research",
        "bootstrap": {"seed": 113, "replicates": 1000, "unit": "whole context with both primary errors"},
        "continuation": "horizon zero for fitting/calibration, three reference-forced tokens for evaluation",
        "no_final_selection": "directions/scales fixed before calibration capture; coefficients fixed before calibration; margins fixed before evaluation capture",
        "diagnostics": "unfitted dense random, in-span mixture and single-axis between-knot midpoint; independent full identity seeds",
        "stopping": "weighted condensation only for scopes passing the predeclared independent ranking gate, using separately reserved condensation_final cases",
        "production_eligible": False}
    write(args.output / "protocol.json", scope)
    return scope


def unchanged(root, protocol):
    if any(digest(Path(__file__).parent / name) != value for name, value in protocol["sources"].items()):
        raise ValueError("registered numerical or experiment sources changed")
    if any(digest(Path(item["path"])) != item["sha256"] for item in protocol["binaries"].values()):
        raise ValueError("registered binary changed")
    if any(digest(root / f"{role}-cases.jsonl") != value for role, value in protocol["cases"].items()):
        raise ValueError("registered cases changed")
    for config in protocol["configs"]:
        binding = protocol["fits"][config["tag"]]
        if (digest(Path(config["model"])) != config["model_sha256"] or
                digest(Path(config["fit"]) / "parameters.npz") != binding["parameters_sha256"] or
                digest(Path(config["fit"]) / "audit.json") != binding["audit_sha256"]):
            raise ValueError("frozen reference weights or baseline changed")


def capture(root, config, role, binaries):
    destination = root / f"capture-{role}-{config['tag']}"
    command = [sys.executable, str(Path(__file__).with_name("run_experiment.py")), binaries["llama-alc-observe"]["path"],
        config["model"], str(destination), "--cases", str(root / f"{role}-cases.jsonl"), "--capture-only",
        "--gpu-layers", config["gpu_layers"], "--cache-type-k", config["cache_type"], "--cache-type-v", config["cache_type"]]
    subprocess.run(command, check=True, env=os.environ.copy())
    values = []
    for mode in ("disabled", "observed"):
        with (destination / f"{mode}.jsonl").open() as stream:
            values.append({row["scenario"]: row["values"] for row in map(json.loads, stream) if row["kind"] == "logits"})
    if values[0] != values[1]:
        raise ValueError("disabled/observed reference mismatch")
    write(destination / "observer-control.json", {"scenarios": len(values[0]), "max_logit_abs": 0})
    print("capture", role, config["tag"], "complete", flush=True)
    return destination


def error_rows(config, capture_root, layer):
    capture = read_reference_capture(capture_root, layer, config['model_sha256'])
    with np.load(Path(config['fit']) / 'parameters.npz', allow_pickle=False) as archive:
        parameters = dict(archive)
    for row in capture.records.values():
        before = np.array(row['row']['before'])
        row['errors'] = predictor(parameters, layer, before, row['state'])
    return capture.manifest, capture.records


def discover(root, config, discovery_capture, fitting_capture, layer, protocol):
    destination = root / f"design-{config['tag']}-L{layer}"
    destination.mkdir()
    manifest, rows = error_rows(config, discovery_capture, layer)
    source = {"schema": "alc-scale-discovery-input.v1", "config": protocol["discovery"],
        "observations": [{"state_norm": float(np.linalg.norm(r["state"])), "error_norm": float(np.linalg.norm(e))}
            for r in rows.values() for e in r["errors"].values()]}
    write(destination / "discovery-input.json", source)
    binary = protocol["binaries"]["llama-alc-calibrate"]["path"]
    subprocess.run([binary, str(destination / "discovery-input.json"), str(destination / "discovery.json")], check=True)
    _, fitting_rows = error_rows(config, fitting_capture, layer)
    matrix = np.stack([r["errors"][name] for r in fitting_rows.values() for name in PRIMARY_ERRORS])
    _, singular, vectors = np.linalg.svd(matrix, full_matrices=False)
    if len(singular) < 4 or singular[3] <= singular[0] * 1e-8:
        raise ValueError("insufficient independent fitting error directions")
    basis = vectors[:4]
    for v in basis:
        if v[np.argmax(np.abs(v))] < 0: v *= -1
    basis_path = destination / "basis.npy"; np.save(basis_path, basis, allow_pickle=False)
    scales = json.loads((destination / "discovery.json").read_text())["scales"]
    design = {"basis_sha256": digest(basis_path), "basis_path": str(basis_path.resolve()), "scales": scales,
        "singular_values": singular.tolist(), "fitting_scenarios": sorted(fitting_rows),
        "discovery_scenarios": sorted(rows), "execution": {k: manifest[k] for k in
            ("layer_devices", "effective_n_gpu_layers", "cache_type_k", "cache_type_v")},
        "basis_energy_fraction": float(np.sum(singular[:4]**2) / np.sum(singular**2))}
    design["key"] = f"{config['model_sha256']}:{layer}:{digest(root / 'protocol.json')}:{design['basis_sha256']}"
    write(destination / "design.json", design)
    return design


def prepare(root, config, role, capture_root, layer, design, output):
    manifest, rows = error_rows(config, capture_root, layer)
    if {k: manifest[k] for k in design["execution"]} != design["execution"]:
        raise ValueError("execution changed after discovery")
    basis = np.load(design["basis_path"], allow_pickle=False)
    if digest(Path(design["basis_path"])) != design["basis_sha256"]:
        raise ValueError("fitting basis changed")
    cases = {r["scenario"]: r for r in map(json.loads, (root / f"{role}-cases.jsonl").read_text().splitlines())}
    endpoints = endpoint_choices(capture_root / "observed.jsonl", cases, verify)
    protocol = {"schema": "alc-functional-probes.v1", "model_path": config["model"], "model_sha256": config["model_sha256"],
        "architecture": manifest["architecture"], "width": manifest["width"], "patch_layer": layer + 1,
        "horizon": 3 if role == "evaluation" else 0, "scenarios": len(rows), "arm_names": ARMS,
        "sensitivity_pairs_per_scenario": 0, "prefix_replay": "state_seq", "scoring_partitions": sorted({c["split"] for c in cases.values()}),
        "measure_response_profile": True, "profile_scales": design["scales"], "profile_rank": len(basis),
        "profile_key": design["key"], "profile_max_evaluations": 66,
        "task_metric": "eight fixed authored rules; labels only in external scoring"}
    diagnostics = {}
    with (output / "probes.jsonl").open("w") as stream:
        stream.write(json.dumps(protocol) + "\n")
        for scenario, record in sorted(rows.items()):
            state = record["state"]
            errors = record["errors"]
            norm = np.linalg.norm(errors["ridge"])
            rng = np.random.default_rng(seed(design["key"] + scenario + ":diagnostics"))
            vector = rng.normal(size=len(state)); vector *= norm / np.linalg.norm(vector)
            c = rng.normal(size=len(basis)); c *= norm / np.linalg.norm(c)
            slot = int(rng.integers(len(design["scales"]) - 1)); axis = int(rng.integers(len(basis)))
            alpha = float(np.sqrt(design["scales"][slot] * design["scales"][slot + 1]))
            sign = 1 if int(rng.integers(2)) else -1
            errors = {**errors, "dense_random": vector, "inspan_mixture": c @ basis,
                "curve_midpoint": sign * alpha * np.linalg.norm(state) * basis[axis]}
            values = {"identity": state, **{name: (state + e).astype(np.float32).astype(float) for name, e in errors.items()}}
            diagnostics[scenario] = {"midpoint_axis": axis, "midpoint_interval": slot, "midpoint_alpha": alpha,
                "midpoint_sign": sign, "random_seed": seed(design["key"] + scenario + ":diagnostics")}
            stream.write(json.dumps({"scenario": scenario, "split": record["row"]["split"], "text": cases[scenario]["text"],
                "tokens": record["tokens"], "reference_after": state.tolist(), "choice_tokens": endpoints[scenario]["choice_tokens"],
                "choices_text": cases[scenario]["choices_text"], "arms": [{"name": n, "values": values[n].tolist()} for n in ARMS],
                "sensitivity_pairs": [], "response_profile": {"key": design["key"], "basis": basis.tolist()}}, allow_nan=False) + "\n")
    write(output / "diagnostics.json", diagnostics)
    return protocol, endpoints


def measure(root, config, role, capture_root, layer, design, protocol):
    destination = root / f"{role}-{config['tag']}-L{layer}"
    destination.mkdir()
    manifest, endpoints = prepare(root, config, role, capture_root, layer, design, destination)
    run_probes(Path(protocol["binaries"]["llama-alc-functional"]["path"]), destination, manifest, endpoints,
        config["gpu_layers"], config["cache_type"])
    report = json.loads((destination / "report.json").read_text())
    if (report["execution_metadata"] != design["execution"] or
            any(x["logit_max_abs"] != 0 for x in report["checkpoints"] + report["replay_checks"]) or
            any(x["logit_max_abs"] != 0 for x in report["comparisons"] if x["arm"] == "identity")):
        raise ValueError("native paired-state or execution mismatch")
    print("measure", role, config["tag"], layer, "complete", flush=True)
    return report


def numerical_contexts(report, method, selected_errors):
    result = []
    rotation, _ = np.linalg.qr(np.random.default_rng(29).normal(size=(4, 4)))
    for row in report["response_profiles"]:
        profile = copy.deepcopy(row["profile"])
        by_name = {e["name"]: e for e in row["errors"]}
        errors = [copy.deepcopy(by_name[name]) for name in selected_errors]
        if method == "rotated":
            for e in errors: e["coefficients"] = (np.array(e["coefficients"]) @ rotation).tolist()
        elif method == "geometry":
            profile["curves"] = [{"amplitudes": [profile["state_norm"]], "positive_kl": [0], "negative_kl": [0]}]
            for e in errors:
                e["outside_squared"] += float(np.sum(np.array(e["coefficients"])**2)); e["coefficients"] = [0.]
        elif method in ("span_isotropic", "context_only"):
            profile = radial_profile(profile)
            for error in errors:
                squared = float(np.sum(np.array(error["coefficients"])**2))
                if method == "context_only":
                    squared += error["outside_squared"]; error["outside_squared"] = 0.
                error["coefficients"] = [float(np.sqrt(squared))]
        profile["key"] += ":" + method
        result.append({"profile": profile, "errors": [{k: e[k] for k in ("coefficients", "outside_squared", "actual_kl")} for e in errors]})
    return result


def fit_stage(root, config, layer, design, protocol, reports, selected_errors=PRIMARY_ERRORS, methods=METHODS):
    destination = root / f"calibration-{config['tag']}-L{layer}-stage-{len(reports)}"
    destination.mkdir()
    result = {}
    for method in methods:
        document = {"schema": "alc-functional-calibration-input.v1", "config": {
            **protocol["calibration_config"], "max_relative_error": max(design["scales"])},
            "fitting": numerical_contexts(reports["train"], method, selected_errors),
            "calibration": numerical_contexts(reports["calibration"], method, selected_errors) if "calibration" in reports else [],
            "validation": numerical_contexts(reports["evaluation"], method, selected_errors) if "evaluation" in reports else []}
        source, target = destination / f"{method}-input.json", destination / f"{method}.json"
        write(source, document)
        subprocess.run([protocol["binaries"]["llama-alc-calibrate"]["path"], str(source), str(target)], check=True)
        result[method] = json.loads(target.read_text())
    write(destination / "models.json", result)
    return result


def predictions(report, model, method, design, selected_errors=PRIMARY_ERRORS):
    contexts = numerical_contexts(report, method, selected_errors)
    values, actual = [], []
    for context in contexts:
        p = context["profile"]
        for e in context["errors"]:
            total = 0.
            for coefficient, curve in zip(e["coefficients"], p["curves"]):
                x = np.array(curve["amplitudes"]); y = curve["positive_kl"] if coefficient >= 0 else curve["negative_kl"]
                if abs(coefficient) > x[-1]: total = np.nan; break
                total += float(np.interp(coefficient**2, np.r_[0., x*x], np.r_[0., y]))
            outside = e["outside_squared"]; norm2 = outside + float(np.sum(np.array(e["coefficients"])**2))
            if (np.sqrt(norm2) / p["state_norm"] > max(design["scales"]) or
                    (not model["response_observed"] and total > 0) or (not model["outside_observed"] and outside > 0)):
                total = np.nan
            values.append(model["response_scale"] * total + model["outside_scale"] * outside); actual.append(e["actual_kl"])
    values = np.array(values).reshape(-1, len(selected_errors))
    values[~np.isfinite(values).all(axis=1)] = np.nan
    return values, np.array(actual).reshape(-1, len(selected_errors))


def evaluate(root, config, layer, models, reports, design, selected_errors=PRIMARY_ERRORS):
    values = {method: predictions(reports["evaluation"], models[method], method, design, selected_errors)[0] for method in METHODS}
    actual = predictions(reports["evaluation"], models["response"], "response", design, selected_errors)[1]
    for method, v in values.items():
        valid = np.isfinite(v).all(axis=1)
        if int(np.sum(valid)) != models[method]["validation"]["eligible_contexts"]:
            raise ValueError("native and analysis domain decisions differ")
        if valid.any() and not np.isclose(np.mean(np.abs(v[valid] - actual[valid])), models[method]["validation"]["mae"], rtol=1e-9, atol=1e-12):
            raise ValueError("native and analysis predictions differ")
    eligible = np.all(np.stack([np.isfinite(v).all(axis=1) for v in values.values()]), axis=0)
    rng = np.random.default_rng(113); differences = {m: [] for m in ("rotated", "geometry")}
    ids = np.where(eligible)[0]
    ranks = {m: rank_correlation(v[eligible].ravel(), actual[eligible].ravel()) if len(ids) else None for m, v in values.items()}
    if len(ids) >= 2:
        for _ in range(1000):
            chosen = rng.choice(ids, size=len(ids)); ar = actual[chosen].ravel()
            primary = rank_correlation(values["response"][chosen].ravel(), ar)
            for method in differences:
                other = rank_correlation(values[method][chosen].ravel(), ar)
                if primary is not None and other is not None: differences[method].append(primary - other)
    intervals = {m: np.quantile(v, [0.05, 0.95]).tolist() if len(v) >= 900 else None for m, v in differences.items()}
    primary_rank = ranks["response"]
    controls_passed = True
    for method in differences:
        other_rank, interval = ranks[method], intervals[method]
        if primary_rank is None or other_rank is None or primary_rank <= other_rank or interval is None or interval[0] <= 0:
            controls_passed = False
    passed = (models["response"]["ranking_valid"] and len(ids) / len(actual) >= 0.8 and
        primary_rank is not None and primary_rank >= 0.5 and controls_passed)
    result = {"schema": "alc-independent-calibration-evaluation.v1", "matched_context_coverage": float(np.mean(eligible)),
        "rank_correlation": ranks, "paired_context_bootstrap_90ci_rank_difference": intervals,
        "independent_ranking_gate_passed": passed, "magnitude_gate_passed": models["response"]["magnitude_valid"],
        "actual_primary_kl": actual.tolist(), "predicted_primary_kl": {m: [[None if not np.isfinite(x) else float(x) for x in row] for row in v] for m, v in values.items()},
        "note": "predeclared context-paired descriptive gates; no final tuning"}
    write(root / f"evaluation-{config['tag']}-L{layer}.json", result)
    return result


def run(args):
    protocol = register(args); root = args.output.resolve()
    captures, designs, reports, stages = {}, {}, {}, {}
    for config in protocol["configs"]:
        tag = config["tag"]
        captures[tag] = {role: capture(root, config, role, protocol["binaries"]) for role in ("discovery", "train")}
        for layer in LAYERS:
            key = f"{tag}-L{layer}"
            designs[key] = discover(root, config, captures[tag]["discovery"], captures[tag]["train"], layer, protocol)
    write(root / "measurement-lock.json", designs)
    for config in protocol["configs"]:
        for layer in LAYERS:
            key = f"{config['tag']}-L{layer}"
            reports[key] = {"train": measure(root, config, "train", captures[config["tag"]]["train"], layer, designs[key], protocol)}
            stages[key] = fit_stage(root, config, layer, designs[key], protocol, reports[key])
    write(root / "coefficient-lock.json", stages)
    for config in protocol["configs"]:
        cap = capture(root, config, "calibration", protocol["binaries"])
        for layer in LAYERS:
            key = f"{config['tag']}-L{layer}"
            reports[key]["calibration"] = measure(root, config, "calibration", cap, layer, designs[key], protocol)
            models = fit_stage(root, config, layer, designs[key], protocol, reports[key])
            for method in METHODS:
                for field in ("response_scale", "outside_scale"):
                    if models[method][field] != stages[key][method][field]: raise ValueError("calibration changed fitted coefficients")
            stages[key] = models
    write(root / "calibration-lock.json", stages)
    if list(root.glob("capture-evaluation-*")): raise ValueError("evaluation started before calibration lock")
    print("All bases/scales/coefficients/margins locked before evaluation capture", flush=True)
    results = {}
    for config in protocol["configs"]:
        cap = capture(root, config, "evaluation", protocol["binaries"])
        for layer in LAYERS:
            key = f"{config['tag']}-L{layer}"
            reports[key]["evaluation"] = measure(root, config, "evaluation", cap, layer, designs[key], protocol)
            models = fit_stage(root, config, layer, designs[key], protocol, reports[key])
            for method in METHODS:
                for field in ("response_scale", "outside_scale", "upper_margin"):
                    if models[method][field] != stages[key][method][field]: raise ValueError("evaluation changed calibrated parameters")
            results[key] = evaluate(root, config, layer, models, reports[key], designs[key])
            print("FINAL", key, results[key], flush=True)
    unchanged(root, protocol)
    write(root / "results.json", {"schema": "alc-independent-calibration-results.v1", "groups": results,
        "protocol_sha256": digest(root / "protocol.json"), "production_eligible": False})
    print("Independent calibration study complete", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("bin", "previous_lock", "output"): parser.add_argument(name, type=Path)
    args = parser.parse_args()
    args.bin = args.bin.resolve(); args.previous_lock = args.previous_lock.resolve(); args.output = args.output.resolve()
    run(args)


if __name__ == "__main__":
    main()
