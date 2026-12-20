"""Capture two serial reference runs with model/source provenance, then analyze."""
import argparse
import hashlib
import json
import os
import shutil
from pathlib import Path
import subprocess
import sys
from artifacts.provenance import snapshot_sources


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as stream:
        for data in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(data)
    return h.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("model", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--cases", type=Path, default=Path(__file__).with_name("cases.jsonl"))
    parser.add_argument("--gpu-layers", default="auto")
    parser.add_argument("--cache-type-k", choices=("f16", "f32"), default="f16")
    parser.add_argument("--cache-type-v", choices=("f16", "f32"), default="f16")
    parser.add_argument("--dimensions", type=int, nargs="+", default=[32, 64, 128, 256])
    parser.add_argument("--seeds", type=int, nargs="+", default=[11, 23, 47])
    parser.add_argument("--future-layer", type=int)
    parser.add_argument("--capture-only", action="store_true")
    parser.add_argument("--timeout-seconds", type=int)
    parser.add_argument("--endpoint-only", action="store_true")
    parser.add_argument("--chat", action="store_true")
    parser.add_argument("--max-prompt-tokens", type=int, default=64)
    parser.add_argument("--context-size", type=int, default=128)
    args = parser.parse_args()
    if args.timeout_seconds is not None and args.timeout_seconds < 1: parser.error("timeout must be positive")
    args.output.mkdir(parents=True, exist_ok=False)
    root = Path(__file__).resolve().parents[3]
    provenance = {"schema": "alc-run.v1", "model_sha256": sha256(args.model),
                  "python_version": sys.version,
                  "binary_sha256": sha256(args.binary), "cases_sha256": sha256(args.cases),
                  "source_revision": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip(),
                  "source_diff": subprocess.check_output(["git", "diff", "--", "pocs/agent"], cwd=root, text=True),
                  "sources": {}, "commands": [], "status": "incomplete"}
    provenance["sources"] = snapshot_sources(args.output)
    provenance["source_snapshot"] = "sources/"
    provenance_path = args.output / "provenance.json"
    provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
    for mode in ("disabled", "observed"):
        cmd = [str(args.binary.resolve()), "-m", str(args.model.resolve()), "-t", "8", "-c", str(args.context_size),
               "-ngl", args.gpu_layers, "-ctk", args.cache_type_k, "-ctv", args.cache_type_v,
               "--log-verbosity", "3", "--alc-cases", str(args.cases.resolve()),
               "--alc-output", str((args.output / f"{mode}.jsonl").resolve())]
        if args.endpoint_only: cmd.append('--alc-endpoint-only')
        if args.chat: cmd.append('--alc-chat')
        if args.max_prompt_tokens != 64: cmd += ['--alc-max-prompt-tokens', str(args.max_prompt_tokens)]
        if mode == "disabled":
            cmd.append("--alc-disabled")
        provenance["commands"].append(cmd)
        provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
        with open(args.output / f"{mode}.log", "w") as log:
            subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=args.timeout_seconds)
    if sha256(args.model) != provenance["model_sha256"]:
        raise ValueError("model changed during capture")
    if sha256(args.binary) != provenance["binary_sha256"]:
        raise ValueError("binary changed during capture")
    if sha256(args.cases) != provenance["cases_sha256"] or any(
            sha256(Path(__file__).parent / name) != value for name, value in provenance["sources"].items()):
        raise ValueError("cases or experimental sources changed during capture")
    provenance["captures"] = {mode: sha256(args.output / f"{mode}.jsonl") for mode in ("disabled", "observed")}
    if args.capture_only:
        provenance["mode"] = "capture-only"
        provenance["status"] = "complete"
        provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
        return
    cmd = [sys.executable, str(Path(__file__).with_name("experiment.py")), str(args.output / "observed.jsonl"),
           str(args.output / "analysis"), "--disabled", str(args.output / "disabled.jsonl"),
           "--provenance", str(provenance_path)]
    cmd += ["--dimensions", *map(str, args.dimensions), "--seeds", *map(str, args.seeds)]
    if args.future_layer is not None:
        cmd += ["--future-layer", str(args.future_layer)]
    provenance["commands"].append(cmd)
    provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")
    subprocess.run(cmd, check=True, env={**os.environ, "OPENBLAS_NUM_THREADS": "8"})
    provenance["status"] = "complete"
    provenance_path.write_text(json.dumps(provenance, indent=2) + "\n")


if __name__ == "__main__":
    main()
