"""Locked offline FFN proposals, GPU continuation probes, and exact task scoring."""
import argparse
import json
import os
import shutil
from pathlib import Path
import subprocess
import sys

import numpy as np

from experiment import digest, load, predict_dynamics, ridge
from task_cases import verify


from evaluation.native_records import summarize
from runtime.native_process import run_probes
from evaluation.answers import endpoint_choices as _endpoint_choices

def endpoint_choices(capture, cases, verifier=verify):
    return _endpoint_choices(capture, cases, verifier)


def require_sideband_binding(artifact, manifest, capture_hash, model_hash, layer, target):
    schema = "alc-linear-sideband.v1" if target == "delta" else "alc-future-sideband.v1"
    if (artifact.get("schema") != schema or artifact.get("layer") != layer or artifact.get("operation") != "ffn" or
            artifact.get("capture_sha256") != capture_hash or artifact.get("manifest", {}).get("model_sha256") != model_hash):
        raise ValueError("sideband model/layer/operation binding mismatch")
    for key in ("layout", "architecture", "width", "layers", "quantization", "tokenizer", "template_applied"):
        if key not in manifest or artifact["manifest"].get(key) != manifest[key]:
            raise ValueError("sideband capture layout mismatch")


def prepare(run, cases_path, output):
    provenance = json.loads((run / "provenance.json").read_text())
    if provenance["status"] != "complete" or digest(cases_path) != provenance["cases_sha256"]:
        raise ValueError("incomplete source run or case binding mismatch")
    capture = run / "observed.jsonl"
    if digest(capture) != provenance["captures"]["observed"]:
        raise ValueError("source capture fingerprint mismatch")
    manifest, groups, _ = load(capture)
    layer = manifest["layers"][len(manifest["layers"]) // 2]
    artifact_path = run / "analysis" / f"sideband-{layer}-ffn.json"
    artifact = json.loads(artifact_path.read_text())
    require_sideband_binding(artifact, manifest, provenance["captures"]["observed"], provenance["model_sha256"], layer, "delta")
    candidate = next(c for c in artifact["candidates"] if c["rank"] == 32 and c["seed"] == 11)
    if candidate["prediction_target"] != "delta":
        raise ValueError("residual sideband target mismatch")
    future_path = run / "analysis" / f"future-sideband-{layer}-ffn.json"
    future = json.loads(future_path.read_text())
    require_sideband_binding(future, manifest, provenance["captures"]["observed"], provenance["model_sha256"], layer, "after")
    future_candidate = next(c for c in future["candidates"] if c["rank"] == 32 and c["seed"] == 11)
    if future_candidate["prediction_target"] != "after":
        raise ValueError("future-state sideband target mismatch")
    cases = {c["scenario"]: c for c in (json.loads(line) for line in cases_path.read_text().splitlines())}
    if len(cases) != len(cases_path.read_text().splitlines()):
        raise ValueError("duplicate fixture scenario")
    # One underlying arithmetic task cannot be assigned to different splits.
    tasks = set()
    for case in cases.values():
        verify(case)
        task = case["task"]
        key = (task["kind"], task["a"], task["b"])
        if key in tasks:
            raise ValueError("duplicate underlying arithmetic task")
        tasks.add(key)
    endpoints = endpoint_choices(capture, cases)
    if set(endpoints) != set(cases):
        raise ValueError("endpoint/fixture coverage mismatch")
    rows = groups[layer, "ffn"]
    train = [r for r in rows if r["split"] == "train"]
    xm, ym = np.array(candidate["input_mean"]), np.array(candidate["residual_mean"])
    scale = candidate["input_scale"]
    x = (np.array([r["before"] for r in train]) - xm) / scale
    y = np.array([r["delta"] for r in train]) - ym
    raw = ridge(x, y)
    pca = np.linalg.svd(x, full_matrices=False)[2][:32].T
    pca_fit = ridge(x @ pca, y)
    direct_candidate = dict(candidate, encoder=candidate["direct_encoder"], predictor=candidate["direct_predictor"])
    by_case = {}
    for row in rows:
        by_case.setdefault(row["scenario"], []).append(row)
    selected = sorted(s for s, case in cases.items() if case["split"] in ("validation", "evaluation"))
    probe_manifest = {"schema": "alc-functional-probes.v1", "model_path": manifest["model_path"],
        "model_sha256": provenance["model_sha256"], "architecture": manifest["architecture"], "width": manifest["width"],
        "patch_layer": layer + 1, "horizon": 3, "scenarios": len(selected), "rank": 32, "seed": 11,
        "selection": "fixed middle-layer FFN, all validation/evaluation scenarios; no outcome-based selection",
        "capture_sha256": digest(capture), "sideband_sha256": digest(artifact_path), "cases_sha256": digest(cases_path)}
    probe_manifest["future_sideband_sha256"] = digest(future_path)
    with output.open("w") as stream:
        stream.write(json.dumps(probe_manifest) + "\n")
        for scenario in selected:
            history = sorted(by_case[scenario], key=lambda r: r["position"])
            row = history[-1]
            before, after = np.array(row["before"]), np.array(row["after"])
            xx = (before - xm) / scale
            values = {"identity": after, "zero": before, "mean": before + ym,
                "linear_regression": before + xx @ raw + ym,
                "pca_regression": before + xx @ pca @ pca_fit + ym,
                "linear_jepa_inspired": before + predict_dynamics(before, candidate),
                "matched_direct_residual": before + predict_dynamics(before, direct_candidate)}
            values["future_state_latent"] = predict_dynamics(before, future_candidate)
            direction = np.random.default_rng(11).normal(size=len(before))
            direction /= np.linalg.norm(direction)
            pairs = []
            for suffix, relative in (("full", 1e-3), ("half", 5e-4)):
                epsilon = relative * max(float(np.linalg.norm(after)), 1.0)
                plus, minus = f"sensitivity_plus_{suffix}", f"sensitivity_minus_{suffix}"
                values[plus], values[minus] = after + epsilon * direction, after - epsilon * direction
                pairs.append({"epsilon": epsilon, "plus": plus, "minus": minus})
            probe = {"scenario": scenario, "split": cases[scenario]["split"], "text": cases[scenario]["text"],
                "tokens": [r["token"] for r in history], "reference_after": after.tolist(),
                "choice_tokens": endpoints[scenario]["choice_tokens"], "choices_text": cases[scenario]["choices_text"],
                "arms": [{"name": name, "values": v.tolist()} for name, v in values.items()], "sensitivity_pairs": pairs}
            stream.write(json.dumps(probe, allow_nan=False) + "\n")
    return probe_manifest, endpoints


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("source_run", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--cases", type=Path, default=Path(__file__).with_name("task-cases.jsonl"))
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=False)
    manifest, endpoints = prepare(args.source_run, args.cases, args.output / "probes.jsonl")
    run_probes(args.binary, args.output, manifest, endpoints)


if __name__ == "__main__":
    main()
