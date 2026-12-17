"""Replay completed scale measurements through the generic C++ calibration module."""
import argparse
import json
from pathlib import Path
import subprocess

from conditioning import snapshot_sources
from experiment import digest
from scale_study import read_sweep


def contexts(data, split, key):
    result, identities = [], []
    for scenario, row in sorted(data["contexts"].items()):
        if row["split"] != split:
            continue
        scales = [row["scales"][str(i)] for i in range(len(row["scales"]))]
        curves = []
        for axis in range(len(scales[0]["epsilon"])):
            amplitudes = [s["epsilon"][axis] for s in scales]
            curves.append({"amplitudes": amplitudes,
                "positive_kl": [s["signed_energy"][axis][0] * a * a for s, a in zip(scales, amplitudes)],
                "negative_kl": [s["signed_energy"][axis][1] * a * a for s, a in zip(scales, amplitudes)]})
        names = sorted(row["actual"])
        result.append({"profile": {"key": key, "state_norm": row["state_norm"], "curves": curves},
            "errors": [{"coefficients": row["errors"][name]["coefficients"],
                "outside_squared": row["errors"][name]["outside_squared"], "actual_kl": row["actual"][name]} for name in names]})
        identities.append({"scenario": scenario, "error_names": names})
    return result, identities


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("binary", "study", "lock", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--target-coverage", type=float, default=0.9)
    parser.add_argument("--minimum-rank-correlation", type=float, default=0.5)
    parser.add_argument("--minimum-context-coverage", type=float, default=0.75)
    parser.add_argument("--minimum-validation-contexts", type=int, default=8)
    args = parser.parse_args()
    protocol = json.loads((args.lock / "lock.json").read_text())
    args.output.mkdir(parents=True, exist_ok=False)
    provenance = {"schema": "alc-functional-calibration-replay.v1",
        "interpretation": "historical measurement replay; not fresh efficacy validation",
        "binary_sha256": digest(args.binary), "protocol_sha256": digest(args.lock / "lock.json"),
        "sources": snapshot_sources(args.output), "groups": {}, "production_eligible": False, "status": "incomplete"}
    for config in protocol["configs"]:
        if not config["primary"]:
            continue
        for layer in config["layers"]:
            name = f'{config["tag"]}-L{layer}'
            development_root = args.study / f"development-{name}"
            final_root = args.study / f"final-{name}"
            development, final = read_sweep(development_root), read_sweep(final_root)
            if development["execution"] != final["execution"]:
                raise ValueError("calibration and evaluation execution mismatch")
            key = f'{config["model_sha256"]}:{layer}:{provenance["protocol_sha256"]}'
            fitting, fitting_ids = contexts(development, "discovery", key)
            calibration, calibration_ids = contexts(development, "calibration", key)
            validation, validation_ids = contexts(final, "evaluation", key)
            if not fitting or not calibration or not validation:
                raise ValueError("missing calibration replay partition")
            groups = [{r["scenario"] for r in ids} for ids in (fitting_ids, calibration_ids, validation_ids)]
            if any(groups[i] & groups[j] for i in range(3) for j in range(i)):
                raise ValueError("context partition leakage")
            document = {"schema": "alc-functional-calibration-input.v1",
                "config": {"max_relative_error": max(protocol["scales"]), "max_outside_fraction": 1,
                    "target_upper_coverage": args.target_coverage, "minimum_rank_correlation": args.minimum_rank_correlation,
                    "minimum_context_coverage": args.minimum_context_coverage,
                    "minimum_validation_contexts": args.minimum_validation_contexts},
                "fitting": fitting, "calibration": calibration, "validation": validation}
            source, target = args.output / f"{name}-input.json", args.output / f"{name}-calibration.json"
            source.write_text(json.dumps(document, allow_nan=False) + "\n")
            source_hash = digest(source)
            command = [str(args.binary.resolve()), str(source.resolve()), str(target.resolve())]
            with (args.output / f"{name}.log").open("w") as log:
                subprocess.run(command, check=True, stdout=log, stderr=subprocess.STDOUT)
            if digest(source) != source_hash:
                raise ValueError("calibration input changed")
            provenance["groups"][name] = {"command": command, "input_sha256": source_hash,
                "output_sha256": digest(target), "execution": final["execution"],
                "partitions": {"fitting": fitting_ids, "calibration": calibration_ids, "validation": validation_ids},
                "measurement_waves": {str(p): {n: digest(p / n) for n in
                    ("results.jsonl", "probes.jsonl", "report.json", "errors.json", "provenance.json")}
                    for root in (development_root, final_root) for p in sorted(root.glob("wave-*"))}}
    if digest(args.binary) != provenance["binary_sha256"] or digest(args.lock / "lock.json") != provenance["protocol_sha256"]:
        raise ValueError("calibration replay inputs changed")
    if any(digest(Path(__file__).parent / name) != value for name, value in provenance["sources"].items()):
        raise ValueError("calibration replay sources changed")
    provenance["status"] = "complete"
    (args.output / "provenance.json").write_text(json.dumps(provenance, indent=2) + "\n")


if __name__ == "__main__":
    main()
