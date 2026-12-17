"""Native record validation and aggregation; no model execution."""
import json
import numpy as np
from .answers import score_comparisons

def summarize(results_path, endpoints):
    comparisons, sensitivities, replays = [], [], []
    sensitivity_metrics = []
    checkpoints, differences = [], []
    profiles = []
    trajectory_profiles = []
    completion = manifest = None
    with results_path.open() as stream:
        for line in stream:
            row = json.loads(line)
            if completion is not None:
                raise ValueError("data after functional completion")
            if row["kind"] == "manifest":
                if manifest is not None or comparisons:
                    raise ValueError("misplaced functional manifest")
                manifest = row
            elif manifest is None:
                raise ValueError("missing functional manifest")
            elif row["kind"] == "comparison":
                comparisons.append(row)
            elif row["kind"] == "directional_sensitivity":
                sensitivities.append(row)
            elif row["kind"] == "sensitivity_metric":
                sensitivity_metrics.append(row)
            elif row["kind"] == "checkpoint_check":
                checkpoints.append(row)
            elif row["kind"] == "difference_diagnostics":
                differences.append(row)
            elif row["kind"] == "response_profile":
                profiles.append(row)
            elif row["kind"] == "trajectory_response_profile":
                trajectory_profiles.append(row)
            elif row["kind"] == "replay_check":
                replays.append(row)
            elif row["kind"] == "completion":
                completion = row
            else:
                raise ValueError("unknown functional record")
    protocol = {} if manifest is None else manifest.get("probe_manifest", {})
    partitions = protocol.get("scoring_partitions", ["validation", "evaluation"])
    if (not partitions or len(set(partitions)) != len(partitions) or
            any(s not in ("discovery", "train", "calibration", "validation", "evaluation") for s in partitions)):
        raise ValueError("invalid scoring partitions")
    horizon = protocol.get("horizon", 3)
    if type(horizon) is not int or not 0 <= horizon <= 3:
        raise ValueError("invalid continuation horizon")
    selected = {s for s, e in endpoints.items() if e["split"] in partitions}
    if manifest is None or completion is None or completion["scenarios"] != len(selected):
        raise ValueError("incomplete functional run")
    names = {"identity", "zero", "mean", "linear_regression", "pca_regression", "linear_jepa_inspired", "matched_direct_residual",
             "future_state_latent",
             "sensitivity_plus_full", "sensitivity_minus_full", "sensitivity_plus_half", "sensitivity_minus_half"}
    if "arm_names" in protocol:
        declared = protocol["arm_names"]
        if not declared or len(declared) > 12 or len(set(declared)) != len(declared) or "identity" not in declared:
            raise ValueError("invalid declared functional arms")
        names = set(declared)
    pair_count = protocol.get("sensitivity_pairs_per_scenario", 2)
    metric_export = protocol.get("export_sensitivity_metric", False)
    if type(pair_count) is not int or not 0 <= pair_count <= (5 if metric_export else 2):
        raise ValueError("invalid declared sensitivity coverage")
    actual = [(r["scenario"], r["arm"], r["step"]) for r in comparisons]
    expected = {(s, name, step) for s in selected for name in names for step in range(horizon + 1)}
    if len(actual) != len(expected) or set(actual) != expected or any(not r["patch_applied"] for r in comparisons):
        raise ValueError("incomplete functional arm/step coverage")
    if len(replays) != len(selected) or {r["scenario"] for r in replays} != selected:
        raise ValueError("incomplete replay coverage")
    if protocol.get("prefix_replay", "rebuild") == "state_seq":
        if (len(checkpoints) != len(selected) or {r["scenario"] for r in checkpoints} != selected or
                any(not np.isfinite(r["logit_max_abs"]) or r["logit_max_abs"] < 0 or r["bytes"] <= 0 or r["bytes"] > 64 * 1024 * 1024 for r in checkpoints)):
            raise ValueError("incomplete checkpoint coverage")
    elif checkpoints:
        raise ValueError("undeclared checkpoint")
    if len(sensitivities) != pair_count * len(selected) or (pair_count and {r["scenario"] for r in sensitivities} != selected):
        raise ValueError("incomplete sensitivity coverage")
    for scenario in selected:
        radii = [r["epsilon"] for r in sensitivities if r["scenario"] == scenario]
        if (not metric_export and len(set(radii)) != pair_count) or any(not np.isfinite(e) or e <= 0 for e in radii):
            raise ValueError("invalid sensitivity radius coverage")
    if metric_export:
        directions = protocol.get("sensitivity_direction_names", [])
        if len(directions) != pair_count or len(set(directions)) != pair_count or not pair_count:
            raise ValueError("invalid sensitivity direction contract")
        actual_metrics = [(r["scenario"], r["step"]) for r in sensitivity_metrics]
        if len(actual_metrics) != len(selected) * (horizon + 1) or set(actual_metrics) != {(s, step) for s in selected for step in range(horizon + 1)}:
            raise ValueError("incomplete sensitivity metric coverage")
        for scenario in selected:
            rows = [r for r in sensitivities if r["scenario"] == scenario]
            if ({r.get("direction") for r in rows} != set(directions) or
                    any(r.get("split") != endpoints[scenario]["split"] or
                        not np.isfinite(r.get("center_error_relative", np.nan)) or r["center_error_relative"] > 1e-3 for r in rows)):
                raise ValueError("invalid applied sensitivity coverage")
        for row in sensitivity_metrics:
            if row["directions"] != directions or row["split"] != endpoints[row["scenario"]]["split"]:
                raise ValueError("sensitivity metric identity mismatch")
            for key in ("fisher_gram", "logit_gram", "input_gram"):
                gram = np.asarray(row[key])
                if (gram.shape != (pair_count, pair_count) or not np.isfinite(gram).all() or
                        not np.allclose(gram, gram.T, atol=1e-10, rtol=1e-8) or
                        np.linalg.eigvalsh(gram).min() < -1e-8 * max(1., float(np.linalg.norm(gram)))):
                    raise ValueError("invalid sensitivity Gram matrix")
    elif sensitivity_metrics:
        raise ValueError("undeclared sensitivity metric")
    if protocol.get("export_difference_diagnostics", False):
        actual_differences = [(r["scenario"], r["step"], r["direction"]) for r in differences]
        expected_differences = {(s, step, d) for s in selected for step in range(horizon + 1) for d in protocol.get("sensitivity_direction_names", [])}
        if not metric_export or len(actual_differences) != len(expected_differences) or set(actual_differences) != expected_differences:
            raise ValueError("incomplete difference diagnostics")
        for row in differences:
            if row["order"] != ["central", "forward", "backward"]:
                raise ValueError("invalid difference order")
            for key in ("fisher_gram", "logit_gram"):
                gram = np.asarray(row[key])
                if (gram.shape != (3, 3) or not np.isfinite(gram).all() or not np.allclose(gram, gram.T) or
                        np.linalg.eigvalsh(gram).min() < -1e-8 * max(1., float(np.linalg.norm(gram)))):
                    raise ValueError("invalid difference Gram matrix")
    elif differences:
        raise ValueError("undeclared difference diagnostics")
    profile_horizon = protocol.get("profile_horizon", 0)
    if type(profile_horizon) is not int or not 0 <= profile_horizon <= horizon or (profile_horizon and not protocol.get("measure_response_profile", False)):
        raise ValueError("invalid response profile horizon")
    if protocol.get("measure_response_profile", False):
        rank, scales = protocol.get("profile_rank", 0), protocol.get("profile_scales", [])
        if (type(rank) is not int or rank < 1 or not scales or len(scales) > 64 or
                not np.isfinite(scales).all() or min(scales) <= 0 or np.any(np.diff(scales) <= 0) or
                2 + 2 * rank * len(scales) > protocol.get("profile_max_evaluations", 0)):
            raise ValueError("invalid response profile contract")
        if len(profiles) != len(selected) or {r["scenario"] for r in profiles} != selected:
            raise ValueError("incomplete response profile coverage")
        actual_trajectory = [(r["scenario"], r.get("step")) for r in trajectory_profiles]
        expected_trajectory = {(s, step) for s in selected for step in range(1, profile_horizon + 1)}
        if len(actual_trajectory) != len(expected_trajectory) or set(actual_trajectory) != expected_trajectory:
            raise ValueError("incomplete trajectory response profile coverage")
        observed_kl = {(r["scenario"], r["arm"], r["step"]): r["kl_reference_to_candidate"] for r in comparisons}
        for row in profiles + trajectory_profiles:
            profile = row["profile"]
            if (row["split"] != endpoints[row["scenario"]]["split"] or row["identity_logit_max_abs"] != 0 or
                    row["evaluations"] != 2 + 2 * rank * len(scales) or not np.isfinite(profile["state_norm"]) or profile["state_norm"] <= 0 or
                    profile["key"] != protocol.get("profile_key") or len(profile["curves"]) != rank):
                raise ValueError("response profile identity mismatch")
            for curve in profile["curves"]:
                arrays = [np.asarray(curve[k]) for k in ("amplitudes", "positive_kl", "negative_kl")]
                if (any(a.shape != (len(scales),) or not np.isfinite(a).all() for a in arrays) or
                        np.any(arrays[0] <= 0) or np.any(np.diff(arrays[0]) <= 0) or np.any(arrays[1] < 0) or np.any(arrays[2] < 0) or
                        not np.allclose(arrays[0] / profile["state_norm"], scales, rtol=1e-3, atol=0)):
                    raise ValueError("invalid response profile curve")
            errors = row["errors"]
            if len(errors) != len(names) - 1 or {e["name"] for e in errors} != names - {"identity"}:
                raise ValueError("incomplete response error coverage")
            for error in errors:
                coefficients = np.asarray(error["coefficients"])
                if (coefficients.shape != (rank,) or not np.isfinite(coefficients).all() or
                        not np.isfinite(error["outside_squared"]) or error["outside_squared"] < 0 or
                        not np.isfinite(error["actual_kl"]) or error["actual_kl"] < 0 or
                        error["actual_kl"] != observed_kl[row["scenario"], error["name"], row.get("step", 0)]):
                    raise ValueError("invalid response error observation")
    elif profiles or trajectory_profiles:
        raise ValueError("undeclared response profile")
    for row in comparisons:
        if row["split"] != endpoints[row["scenario"]]["split"] or row["reference_choice"] not in (0, 1) or row["candidate_choice"] not in (0, 1):
            raise ValueError("functional split/choice mismatch")
        values = [row[k] for k in ("kl_reference_to_candidate", "top10_overlap", "logit_max_abs")]
        if not np.isfinite(values).all() or row["kl_reference_to_candidate"] < 0 or not 0 <= row["top10_overlap"] <= 1.000001:
            raise ValueError("invalid functional metric")
    scores = score_comparisons(comparisons, endpoints, partitions, names, horizon)
    return {"schema": "alc-functional-summary.v1", "scores": scores, "replay_checks": replays,
        "execution_metadata": {k: manifest[k] for k in ("layer_devices", "effective_n_gpu_layers", "cache_type_k", "cache_type_v") if k in manifest},
        "directional_sensitivities": sensitivities, "sensitivity_metrics": sensitivity_metrics,
        "checkpoints": checkpoints, "difference_diagnostics": differences, "response_profiles": profiles, "trajectory_response_profiles": trajectory_profiles,
        "reference_tasks": endpoints, "comparisons": comparisons,
        "completion": completion, "production_eligible": False, "speedup_evaluated": False,
        "task_metric": protocol.get("task_metric", "exact arithmetic, forced choice between two declared single-token labels; no free-answer claim")}
