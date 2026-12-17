"""Scale-aware research driver; fixtures and selection never enter numerical primitives."""
import argparse
from functools import lru_cache
import json
from pathlib import Path
import subprocess
from typing import Any

import numpy as np

from conditioning import snapshot_sources, source_run
from experiment import digest, effective_rank, fit_linear_dynamics, ridge
from functional import endpoint_choices, require_sideband_binding, run_probes
from sensitivity import fit_nonnegative_l1, gram_cosine, rank_correlation, rms_perturbation, stable_intervals
from sensitivity_study import cases as previous_cases, render_case, verify_case


SCALES = np.logspace(-4, -1, 5).tolist()
LAYERS = [0, 14]
METHODS = ["central_fisher", "finite_kl"]


from artifacts.captures import capture_rows


def fixtures():
    development = []
    for i, original in enumerate(previous_cases()):
        development.append(dict(original, split="discovery" if i < 4 else "calibration",
            partition_role="retired previous fixtures; development only"))
    final = []
    specs = [("arithmetic", [223, 19], 242, 241), ("copy", ["violet"], "violet", "vioelt"),
             ("code", [9, 6], 54, 55), ("maximum", [17, 23, 11], 23, 17),
             ("arithmetic", [241, 37], 278, 277), ("copy", ["silver"], "silver", "silvre"),
             ("code", [11, 7], 77, 78), ("maximum", [31, 16, 27], 31, 27)]
    for i, (kind, values, correct, wrong) in enumerate(specs):
        task = {"kind": kind, "values": values}
        options = [wrong, correct] if (i + i // 4) % 2 == 0 else [correct, wrong]
        case = {"scenario": f"scale-final-{i}", "split": "evaluation", "partition_role": "new final",
            "task": task, "answers": options, "choices_text": [" A", " B"], "text": render_case(task, options)}
        verify_case(case)
        final.append(case)
    return development, final


def fit(training, output):
    output.mkdir(parents=True, exist_ok=False)
    sources = snapshot_sources(output)
    provenance, manifest, groups = source_run(training)
    arrays, audits = {}, {}
    for layer in LAYERS:
        artifact = json.loads((training / "analysis" / f"sideband-{layer}-ffn.json").read_text())
        require_sideband_binding(artifact, manifest, provenance["captures"]["observed"], provenance["model_sha256"], layer, "delta")
        c = next(c for c in artifact["candidates"] if c["rank"] == 32 and c["seed"] == 11)
        rows = [r for r in groups[layer, "ffn"] if r["split"] == "train"]
        xm, ym = np.array(c["input_mean"]), np.array(c["target_mean"])
        x = (np.array([r["before"] for r in rows]) - xm) / c["input_scale"]
        y = np.array([r["delta"] for r in rows]) - ym
        encoder, _ = fit_linear_dynamics(x, y @ np.array(c["teacher"]))
        values = {"raw": ridge(x, y), "encoder": encoder, "decoder": np.array(c["decoder"]),
                  "input_mean": xm, "target_mean": ym, "input_scale": np.array(c["input_scale"])}
        arrays.update({f"L{layer}_{k}": v for k, v in values.items()})
        sx, sy = np.linalg.svd(x, compute_uv=False), np.linalg.svd(y, compute_uv=False)
        audits[str(layer)] = {"observations": len(rows), "training_scenarios": sorted({r["scenario"] for r in rows}),
            "input_rank_at_1e-8": int(np.sum(sx > sx[0] * 1e-8)), "residual_effective_rank": effective_rank(sy)}
    np.savez_compressed(output / "parameters.npz", **arrays)
    audit = {"schema": "alc-scale-fit.v1", "manifest": manifest, "model_sha256": provenance["model_sha256"],
        "capture_sha256": provenance["captures"]["observed"], "parameters_sha256": digest(output / "parameters.npz"),
        "layers": audits, "sources": sources, "selection": "fixed rank-32 ridge and full ridge, penalty 0.01; train only"}
    if any(digest(Path(__file__).parent / n) != v for n, v in sources.items()):
        raise ValueError("sources changed during scale fit")
    (output / "audit.json").write_text(json.dumps(audit, indent=2) + "\n")


def validate_scales(values):
    scales = np.asarray(values, dtype=float)
    if scales.ndim != 1 or len(scales) < 2 or not np.isfinite(scales).all() or np.any(scales <= 0) or np.any(np.diff(scales) <= 0):
        raise ValueError("scale grid must contain at least two finite positive increasing values")
    return scales.tolist()


def register(binary, fit3, fit25, f32, equality, output, scales=None, case_sets=None, primary_only=False):
    scales = validate_scales(SCALES if scales is None else scales)
    output.mkdir(parents=True, exist_ok=False)
    sources = snapshot_sources(output)
    a3, a25 = [json.loads((p / "audit.json").read_text()) for p in (fit3, fit25)]
    proof = json.loads(equality.read_text())
    f32_hash = digest(f32)
    hashes = {x["model_sha256"] for x in proof["conditions"]}
    if not {a3["model_sha256"], f32_hash}.issubset(hashes) or proof["verified_equal_dequantized_tensors"] != 310:
        raise ValueError("missing exact decoded-weight comparison")
    development, final = fixtures() if case_sets is None else case_sets
    for name, rows in (("development", development), ("final", final), ("diagnostic", development[:3])):
        (output / f"{name}-cases.jsonl").write_text("".join(json.dumps(c) + "\n" for c in rows))
    configs = []
    for tag, audit, fit_root in (("q3-gpu", a3, fit3), ("q25-gpu", a25, fit25)):
        configs.append({"tag": tag, "model": audit["manifest"]["model_path"], "model_sha256": audit["model_sha256"],
            "fit": str(fit_root.resolve()), "gpu_layers": "auto", "cache_type": "f16", "primary": True,
            "layers": LAYERS, "canonical": tag})
    for storage, model, model_hash in (("q8", a3["manifest"]["model_path"], a3["model_sha256"]), ("f32", str(f32.resolve()), f32_hash)):
        for cache in ("f16", "f32"):
            configs.append({"tag": f"q3-{storage}-cpu-{cache}", "model": model, "model_sha256": model_hash,
                "fit": str(fit3.resolve()), "gpu_layers": "0", "cache_type": cache, "primary": False,
                "layers": [14], "canonical": "q3-gpu"})
    if primary_only:
        configs = [c for c in configs if c["primary"]]
    fits = {}
    for root in (fit3, fit25):
        audit = json.loads((root / "audit.json").read_text())
        if digest(root / "parameters.npz") != audit["parameters_sha256"]:
            raise ValueError("changed scale fit")
        fits[str(root.resolve())] = {"audit_sha256": digest(root / "audit.json"), "parameters_sha256": audit["parameters_sha256"]}
    protocol = {"schema": "alc-scale-lock.v1", "binary_sha256": digest(binary), "sources": sources,
        "source_revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=Path(__file__).resolve().parents[3], text=True).strip(),
        "scales": scales, "configs": configs, "fits": fits, "weight_equality_sha256": digest(equality),
        "cases": {n: digest(output / f"{n}-cases.jsonl") for n in ("development", "final", "diagnostic")},
        "direction_seed": 113, "directions": "canonical deployed ridge error and an orthogonal random vector; shared across paired numerical modes",
        "stability": {"relative_energy_tolerance": 0.35, "cosine_minimum": 0.9, "calibration_coverage": 0.75,
            "absolute_energy_floor": "max(1e-12, median discovery energy per direction * 1e-6)"},
        "methods": METHODS, "single_scales": "evaluated separately, never presented as robust aggregation",
        "selection": "calibration MAE; then wider interval, lower scale index, method name; robust interval needs >=75% calibration coverage",
        "calibration": "nonnegative L1 complement and geometric scales, same primary absolute-error objective",
        "prediction_gate": "final coverage >=75%, MAE lower than geometry and rotated control, rank correlation not below geometry; descriptive with eight final contexts",
        "diagnostic_scope": "three independent retired contexts, one middle layer; format/kernel confounded, KV type and backend varied explicitly",
        "continuation": "development and numerical diagnostics horizon 0; final deployed runs horizon 3, primary prediction at step 0"}
    (output / "lock.json").write_text(json.dumps(protocol, indent=2) + "\n")


def read_cases(root, name):
    return {c["scenario"]: c for c in map(json.loads, (root / f"{name}-cases.jsonl").read_text().splitlines())}


def predictor(parameters, layer, before, after):
    p = {k: parameters[f"L{layer}_{k}"] for k in ("raw", "encoder", "decoder", "input_mean", "target_mean", "input_scale")}
    x = (before - p["input_mean"]) / p["input_scale"]
    return {"ridge": before + x @ p["raw"] + p["target_mean"] - after,
            "compact": before + x @ p["encoder"] @ p["decoder"] + p["target_mean"] - after}


def prepare(config, capture, canonical, lock, output, binary, layer, wave, final):
    protocol = json.loads((lock / "lock.json").read_text())
    fit_root = Path(config["fit"])
    binding = protocol["fits"][str(fit_root.resolve())]
    if (digest(binary) != protocol["binary_sha256"] or digest(fit_root / "audit.json") != binding["audit_sha256"] or
            digest(fit_root / "parameters.npz") != binding["parameters_sha256"]):
        raise ValueError("changed registered scale inputs")
    case_set = "final" if final else ("development" if config["primary"] else "diagnostic")
    if digest(lock / f"{case_set}-cases.jsonl") != protocol["cases"][case_set]:
        raise ValueError("changed registered cases")
    scales = validate_scales(protocol["scales"])
    if not 0 <= wave < len(scales) - 1:
        raise ValueError("scale wave outside registered grid")
    tasks = read_cases(lock, case_set)
    cp, cm, current_groups, current = capture_rows(capture)
    if canonical.resolve() == capture.resolve():
        bp, bm, base = cp, cm, current
    else:
        bp, bm, _, base = capture_rows(canonical)
    if digest(capture / "observed.jsonl") != cp["captures"]["observed"] or digest(canonical / "observed.jsonl") != bp["captures"]["observed"]:
        raise ValueError("changed cached reference capture")
    if cp["model_sha256"] != config["model_sha256"] or cp["cases_sha256"] != protocol["cases"][case_set]:
        raise ValueError("scale capture binding mismatch")
    if cm["width"] != bm["width"] or cm["architecture"] != bm["architecture"] or cm["tokenizer"] != bm["tokenizer"]:
        raise ValueError("paired reference layout mismatch")
    if cm["cache_type_k"] != config["cache_type"] or cm["cache_type_v"] != config["cache_type"]:
        raise ValueError("KV precision mismatch")
    with np.load(fit_root / "parameters.npz", allow_pickle=False) as archive:
        parameters = dict(archive)
    endpoints = endpoint_choices(capture / "observed.jsonl", tasks, verify_case)
    pair_names = [f"s{i}_{d}" for i in (wave, wave + 1) for d in ("error", "random")]
    arm_names = ["identity"] + [f"{n}_{sign}" for n in pair_names for sign in ("plus", "minus")]
    if wave == 0:
        arm_names += ["ridge", "compact"]
    manifest = {"schema": "alc-functional-probes.v1", "model_path": config["model"], "model_sha256": config["model_sha256"],
        "architecture": cm["architecture"], "width": cm["width"], "patch_layer": layer + 1, "horizon": 3 if final else 0,
        "scenarios": len(tasks), "arm_names": arm_names, "sensitivity_pairs_per_scenario": 4,
        "sensitivity_direction_names": pair_names, "export_sensitivity_metric": True, "export_difference_diagnostics": True,
        "prefix_replay": "state_seq", "scoring_partitions": sorted({c["split"] for c in tasks.values()}),
        "lock_sha256": digest(lock / "lock.json"), "current_capture_sha256": cp["captures"]["observed"],
        "canonical_capture_sha256": bp["captures"]["observed"], "scale_indices": [wave, wave + 1], "scales": scales,
        "task_metric": "four exact authored task rules; label scoring outside numerical primitives"}
    metadata = {}
    with (output / "probes.jsonl").open("w") as stream:
        stream.write(json.dumps(manifest) + "\n")
        for index, scenario in enumerate(sorted(tasks)):
            row, source = current[layer, scenario], base[layer, scenario]
            before, after = np.array(row["before"]), np.array(row["after"])
            errors = predictor(parameters, layer, before, after)
            canonical_error = predictor(parameters, layer, np.array(source["before"]), np.array(source["after"]))["ridge"]
            if np.linalg.norm(canonical_error) <= 1e-12:
                raise ValueError("zero canonical error direction; no silent substitution")
            direction = canonical_error / np.linalg.norm(canonical_error)
            # Stable task identity hash preserves shared axes when a diagnostic subset is used.
            seed = 113 + int.from_bytes(scenario.encode(), "little") % (2**32)
            random = np.random.default_rng(seed).normal(size=len(direction)); random -= direction * (direction @ random)
            random /= np.linalg.norm(random)
            basis = np.stack([direction, random], axis=1)
            values, pairs = {"identity": after}, []
            info = {"split": row["split"], "family": tasks[scenario]["task"]["kind"], "state_norm": float(np.linalg.norm(after)), "errors": {}}
            for s in (wave, wave + 1):
                for d, v in zip(("error", "random"), basis.T):
                    name = f"s{s}_{d}"
                    delta = rms_perturbation(after, v, scales[s])
                    plus, minus = (after + delta).astype(np.float32).astype(float), (after - delta).astype(np.float32).astype(float)
                    epsilon = float(np.linalg.norm((plus - minus) / 2))
                    if epsilon <= 0:
                        raise ValueError("unresolvable applied perturbation")
                    values[f"{name}_plus"], values[f"{name}_minus"] = plus, minus
                    pairs.append({"direction": name, "plus": f"{name}_plus", "minus": f"{name}_minus", "epsilon": epsilon})
            for name, error in errors.items():
                value = (after + error).astype(np.float32).astype(float)
                actual = value - after.astype(np.float32).astype(float)
                c = actual @ basis
                info["errors"][name] = {"coefficients": c.tolist(), "norm_squared": float(actual @ actual),
                    "outside_squared": float(np.sum((actual - basis @ c) ** 2)),
                    "relative_norm": float(np.linalg.norm(actual) / np.linalg.norm(after))}
                if wave == 0:
                    values[name] = value
            metadata[scenario] = info
            history = sorted([r for r in current_groups[layer, "ffn"] if r["scenario"] == scenario], key=lambda r: r["position"])
            stream.write(json.dumps({"scenario": scenario, "split": row["split"], "text": tasks[scenario]["text"],
                "tokens": [r["token"] for r in history], "reference_after": after.tolist(), "choice_tokens": endpoints[scenario]["choice_tokens"],
                "choices_text": tasks[scenario]["choices_text"], "arms": [{"name": n, "values": values[n].tolist()} for n in arm_names],
                "sensitivity_pairs": pairs}, allow_nan=False) + "\n")
    (output / "errors.json").write_text(json.dumps(metadata, allow_nan=False) + "\n")
    return manifest, endpoints


def read_sweep(root):
    with (root / "wave-0" / "probes.jsonl").open() as stream:
        scales = validate_scales(json.loads(next(stream)).get("scales", SCALES))
    cases: dict[str, Any] = {}
    duplicate_error = 0.
    placements = []
    for wave in range(len(scales) - 1):
        folder = root / f"wave-{wave}"
        provenance = json.loads((folder / "provenance.json").read_text())
        if provenance["status"] != "complete" or digest(folder / "results.jsonl") != provenance["results_sha256"]:
            raise ValueError("incomplete or changed scale wave")
        report = json.loads((folder / "report.json").read_text())
        metadata = json.loads((folder / "errors.json").read_text())
        if report["probe_manifest"].get("scales", SCALES) != scales:
            raise ValueError("changed scale grid between waves")
        placements.append(report["execution_metadata"])
        if placements[-1] != placements[0]:
            raise ValueError("execution placement changed between paired scales")
        for x in report["checkpoints"] + report["replay_checks"]:
            if x["logit_max_abs"] != 0:
                raise ValueError("non-identical paired reference state")
        comparisons = {(r["scenario"], r["arm"], r["step"]): r for r in report["comparisons"]}
        diffs = {(r["scenario"], r["direction"], r["step"]): r for r in report["difference_diagnostics"]}
        eps = {(r["scenario"], r["direction"]): r["epsilon"] for r in report["directional_sensitivities"]}
        for metric in report["sensitivity_metrics"]:
            scenario, step = metric["scenario"], metric["step"]
            if step != 0:
                continue
            data = cases.setdefault(scenario, {**metadata[scenario], "scales": {}, "adjacent": {}, "actual": {}, "propagation": {}})
            kg, lg = np.array(metric["fisher_gram"]), np.array(metric["logit_gram"])
            for local, scale in enumerate((wave, wave + 1)):
                indices = [local * 2, local * 2 + 1]
                finite, signed, one_sided = [], [], []
                radii = []
                for d in ("error", "random"):
                    name = f"s{scale}_{d}";epsilon = eps[scenario, name];radii.append(epsilon)
                    plus = comparisons[scenario, f"{name}_plus", 0]["kl_reference_to_candidate"]
                    minus = comparisons[scenario, f"{name}_minus", 0]["kl_reference_to_candidate"]
                    finite.append((plus + minus) / epsilon**2)
                    signed.append([plus / epsilon**2, minus / epsilon**2])
                    diagnostic = diffs[scenario, name, 0]
                    one_sided.append({"raw_gram": diagnostic["logit_gram"], "fisher_gram": diagnostic["fisher_gram"],
                        "cosine_forward_backward": gram_cosine(diagnostic["fisher_gram"], 1, 2)})
                entry = {"fisher": kg[np.ix_(indices, indices)].tolist(), "logit": lg[np.ix_(indices, indices)].tolist(),
                    "finite_energy": finite, "signed_energy": signed, "epsilon": radii, "one_sided": one_sided}
                if str(scale) in data["scales"]:
                    old = np.array(data["scales"][str(scale)]["fisher"])
                    duplicate_error = max(duplicate_error, float(np.max(np.abs(old - entry["fisher"]))))
                    if not np.allclose(old, entry["fisher"], atol=1e-10, rtol=1e-8):
                        raise ValueError("same-scale metric changed across replay waves")
                data["scales"][str(scale)] = entry
            data["adjacent"][str(wave)] = {"fisher_cosine": [gram_cosine(kg, d, d + 2) for d in range(2)],
                "raw_cosine": [gram_cosine(lg, d, d + 2) for d in range(2)]}
            if wave == 0:
                for name in ("ridge", "compact"):
                    data["actual"][name] = comparisons[scenario, name, 0]["kl_reference_to_candidate"]
                    data["propagation"][name] = [comparisons[scenario, name, step] for step in range(report["probe_manifest"]["horizon"] + 1)]
    return {"scales": scales, "contexts": cases, "duplicate_scale_max_abs": duplicate_error, "execution": placements[0]}


def energy_arrays(case):
    nscales = len(case["scales"])
    fisher = np.array([np.diag(case["scales"][str(s)]["fisher"]) for s in range(nscales)])
    finite = np.array([case["scales"][str(s)]["finite_energy"] for s in range(nscales)])
    raw = np.array([np.diag(case["scales"][str(s)]["logit"]) for s in range(nscales)])
    cosine = np.array([[np.nan if c is None else c for c in case["adjacent"][str(i)]["fisher_cosine"]] for i in range(nscales - 1)])
    return fisher, finite, raw, cosine


def windows(case, floor):
    fisher, finite, _, cosines = energy_arrays(case)
    # Null directions have no defined cosine; only their absolute-small energy is stable.
    for i in range(len(cosines)):
        for j in range(2):
            if np.isnan(cosines[i, j]) and max(fisher[i, j], fisher[i + 1, j]) <= floor[j]:
                cosines[i, j] = 1.
    return set(stable_intervals(fisher, cosines, floor)) & set(stable_intervals(finite, cosines, floor))


def raw_prediction(case, arm, start, end, method, rotated=False):
    c = np.array(case["errors"][arm]["coefficients"])
    q, _ = np.linalg.qr(np.random.default_rng(29).normal(size=(2, 2)))
    predicted = []
    for scale in range(start, end + 1):
        row = case["scales"][str(scale)]
        gram = np.array(row["fisher"]) if method == "central_fisher" else np.diag(row["finite_energy"])
        if rotated:
            gram = q @ gram @ q.T
        predicted.append(max(0., float(c @ gram @ c) / 2))
    return float(np.median(predicted))


def select(development):
    contexts = development["contexts"]
    discovery = [c for c in contexts.values() if c["split"] == "discovery"]
    calibration = [c for c in contexts.values() if c["split"] == "calibration"]
    if len(discovery) != 4 or len(calibration) != 4:
        raise ValueError("incomplete scale development partitions")
    energies = np.concatenate([energy_arrays(c)[0] for c in discovery])
    floor = np.maximum(1e-12, np.median(energies, axis=0) * 1e-6)
    candidates: list[dict[str, Any]] = []
    nscales = len(calibration[0]["scales"])
    for start in range(nscales):
        for end in range(start, nscales):
            eligible = [c for c in calibration if start == end or (start, end) in windows(c, floor)]
            if len(eligible) < 3:
                continue
            for method in METHODS:
                rows = [(c, arm) for c in eligible for arm in ("ridge", "compact")]
                actual = np.array([c["actual"][a] for c, a in rows])
                predicted = [raw_prediction(c, a, start, end, method) for c, a in rows]
                rotated = [raw_prediction(c, a, start, end, method, True) for c, a in rows]
                outside = [c["errors"][a]["outside_squared"] for c, a in rows]
                beta = fit_nonnegative_l1(outside, actual, predicted)
                rb = fit_nonnegative_l1(outside, actual, rotated)
                prediction = np.array(predicted) + beta * np.array(outside)
                candidates.append({"start": start, "end": end, "method": method, "beta": beta, "rotated_beta": rb,
                    "calibration_coverage": len(eligible) / len(calibration), "calibration_mae": float(np.mean(np.abs(prediction - actual)))})
    best = min(candidates, key=lambda x: (x["calibration_mae"], -(x["end"] - x["start"]), x["start"], x["method"]))
    rows = [(c, a) for c in calibration for a in ("ridge", "compact")]
    geometry = fit_nonnegative_l1([c["errors"][a]["norm_squared"] for c, a in rows], [c["actual"][a] for c, a in rows])
    return {"selected": best, "absolute_energy_floor": floor.tolist(), "geometric_scale": geometry,
        "selection_partition": "calibration only; energy floor discovery only", "candidates": candidates}


def evaluate_predictions(data, selection):
    choice = selection["selected"];floor = np.array(selection["absolute_energy_floor"])
    rows, abstentions = [], []
    for scenario, c in data["contexts"].items():
        if choice["start"] != choice["end"] and (choice["start"], choice["end"]) not in windows(c, floor):
            abstentions.append(scenario)
            continue
        for arm in ("ridge", "compact"):
            outside = c["errors"][arm]["outside_squared"]
            base = raw_prediction(c, arm, choice["start"], choice["end"], choice["method"])
            rotated = raw_prediction(c, arm, choice["start"], choice["end"], choice["method"], True)
            rows.append({"scenario": scenario, "arm": arm, "actual": c["actual"][arm],
                "predicted": base + choice["beta"] * outside,
                "rotated": rotated + choice["rotated_beta"] * outside,
                "geometric": selection["geometric_scale"] * c["errors"][arm]["norm_squared"],
                "projection_fraction": 1 - outside / max(c["errors"][arm]["norm_squared"], 1e-30)})
    scores: dict[str, Any] = {}
    if rows:
        actual = np.array([r["actual"] for r in rows])
        for method in ("predicted", "rotated", "geometric"):
            values = np.array([r[method] for r in rows]);absolute = np.abs(values - actual)
            scores[method] = {"mae": float(np.mean(absolute)), "rmse": float(np.sqrt(np.mean((values - actual)**2))),
                "symmetric_relative_error": float(np.mean(2 * absolute / np.maximum(values + actual, 1e-12))),
                "rank_correlation": rank_correlation(values, actual),
                "by_arm_mae": {a: float(np.mean([abs(r[method] - r["actual"]) for r in rows if r["arm"] == a])) for a in ("ridge", "compact")}}
    coverage = (len(data["contexts"]) - len(abstentions)) / len(data["contexts"])
    rank_ok = bool(scores and scores["predicted"]["rank_correlation"] is not None and scores["geometric"]["rank_correlation"] is not None and
        scores["predicted"]["rank_correlation"] >= scores["geometric"]["rank_correlation"])
    passed = coverage >= 0.75 and rank_ok and all(scores["predicted"]["mae"] < scores[m]["mae"] for m in ("geometric", "rotated"))
    uncertainty = {}
    if rows:
        for control in ("geometric", "rotated"):
            differences = [np.mean([abs(r["predicted"] - r["actual"]) - abs(r[control] - r["actual"])
                for r in rows if r["scenario"] == s]) for s in sorted({r["scenario"] for r in rows})]
            samples = np.random.default_rng(113).choice(differences, size=(2000, len(differences))).mean(axis=1)
            uncertainty[control] = {"per_context_mae_difference": [float(x) for x in differences],
                "paired_scenario_bootstrap_95ci": np.quantile(samples, [0.025, 0.975]).tolist(),
                "note": "descriptive; small authored sample, no multiple-comparison adjustment"}
    return {"coverage": coverage, "abstentions": abstentions, "rows": rows, "scores": scores, "descriptive_gate_passed": passed,
        "uncertainty": uncertainty,
        "aggregation": "median over a validated interval" if choice["start"] != choice["end"] else "single finite scale; no robust aggregation"}


def describe(data, floor=None):
    scales = validate_scales(data.get("scales", SCALES))
    contexts = data["contexts"]
    fisher = np.concatenate([energy_arrays(c)[0] for c in contexts.values()])
    if floor is None:
        floor = np.maximum(1e-12, np.median(fisher, axis=0) * 1e-6)
    floor = np.array(floor)
    raw_floor = np.maximum(1e-12, np.median(np.concatenate([energy_arrays(c)[2] for c in contexts.values()]), axis=0) * 1e-6)
    rows = {}
    for scenario, c in contexts.items():
        f, finite, raw, _ = energy_arrays(c)
        valid = sorted(windows(c, floor))
        raw_cos = np.array([[np.nan if x is None else x for x in c["adjacent"][str(i)]["raw_cosine"]] for i in range(len(scales) - 1)])
        raw_valid = set(stable_intervals(raw, raw_cos, raw_floor))
        rows[scenario] = {"split": c["split"], "family": c["family"], "fisher_energy": f.tolist(), "raw_energy": raw.tolist(),
            "finite_kl_energy": finite.tolist(), "absolute_fisher_variation": np.ptp(f, axis=0).tolist(),
            "adjacent_symmetric_fisher_variation": (2 * np.abs(np.diff(f, axis=0)) / np.maximum(f[1:] + f[:-1], floor)).tolist(),
            "directional_agreement": c["adjacent"], "stable_intervals": [{"indices": [a, b], "alpha": [scales[a], scales[b]],
                "median_fisher_energy": np.median(f[a:b + 1], axis=0).tolist(),
                "median_finite_energy": np.median(finite[a:b + 1], axis=0).tolist(),
                "median_raw_energy": np.median(raw[a:b + 1], axis=0).tolist() if (a, b) in raw_valid else None} for a, b in valid]}
    ranking = {}
    for split in sorted({c["split"] for c in contexts.values()}):
        group = [c for c in contexts.values() if c["split"] == split]
        ranking[split] = [{"alpha_pair": [scales[i], scales[i + 1]],
            "fisher_spearman": rank_correlation(np.concatenate([energy_arrays(c)[0][i] for c in group]),
                np.concatenate([energy_arrays(c)[0][i + 1] for c in group])),
            "raw_spearman": rank_correlation(np.concatenate([energy_arrays(c)[2][i] for c in group]),
                np.concatenate([energy_arrays(c)[2][i + 1] for c in group]))} for i in range(len(scales) - 1)]
    return {"absolute_energy_floor": floor.tolist(), "raw_energy_floor": raw_floor.tolist(), "contexts": rows, "ranking_stability": ranking}


def main():
    p = argparse.ArgumentParser(description=__doc__);commands = p.add_subparsers(dest="action", required=True)
    f = commands.add_parser("fit")
    for n in ("training", "output"):f.add_argument(n, type=Path)
    r = commands.add_parser("register")
    for n in ("binary", "fit3", "fit25", "f32", "equality", "output"):r.add_argument(n, type=Path)
    a = p.parse_args()
    if a.action == "fit":fit(a.training, a.output)
    else:register(a.binary, a.fit3, a.fit25, a.f32, a.equality, a.output)


if __name__ == "__main__":
    main()
