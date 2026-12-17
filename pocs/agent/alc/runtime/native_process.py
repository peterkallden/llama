"""Serial native process execution with frozen producer provenance."""
import json
import os
from pathlib import Path
import subprocess
import sys
import numpy as np
from artifacts.provenance import digest, snapshot_sources, SOURCE_ROOT
from evaluation.native_records import summarize

def run_probes(binary, output, manifest, endpoints, gpu_layers="auto", cache_type="f16"):
    if cache_type not in ("f16", "f32"):
        raise ValueError("unsupported probe cache type")
    probes = output / "probes.jsonl"
    cmd = [str(binary.resolve()), "-m", manifest["model_path"], "-t", "8", "-c", "128", "-ngl", str(gpu_layers),
           "-ctk", cache_type, "-ctv", cache_type,
           "--log-verbosity", "3", "--alc-probes", str(probes.resolve()), "--alc-output", str((output / "results.jsonl").resolve())]
    binding = {"binary_sha256": digest(binary), "probes_sha256": digest(probes),
        "python_version": sys.version, "numpy_version": np.__version__, "sources": {}, "command": cmd, "status": "incomplete"}
    if digest(Path(manifest["model_path"])) != manifest["model_sha256"]:
        raise ValueError("functional model fingerprint mismatch")
    binding["sources"] = snapshot_sources(output)
    binding["source_snapshot"] = "sources/"
    provenance_path = output / "provenance.json"
    provenance_path.write_text(json.dumps(binding, indent=2) + "\n")
    with (output / "runtime.log").open("w") as log:
        subprocess.run(cmd, check=True, stdout=log, stderr=subprocess.STDOUT, env=os.environ.copy())
    if (digest(binary) != binding["binary_sha256"] or digest(probes) != binding["probes_sha256"] or
            digest(Path(manifest["model_path"])) != manifest["model_sha256"] or
            any(digest(SOURCE_ROOT / n) != v for n, v in binding["sources"].items())):
        raise ValueError("functional execution inputs changed")
    summary = summarize(output / "results.jsonl", endpoints)
    summary["probe_manifest"] = manifest
    (output / "report.json").write_text(json.dumps(summary, indent=2, allow_nan=False) + "\n")
    binding["status"] = "complete"
    binding["results_sha256"] = digest(output / "results.jsonl")
    provenance_path.write_text(json.dumps(binding, indent=2) + "\n")
