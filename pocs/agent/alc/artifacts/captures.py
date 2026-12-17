"""Validated reference capture reading, independent of baseline predictors."""
import json
from dataclasses import dataclass
from functools import lru_cache
import numpy as np
from .provenance import digest

def load(path):
    groups, scenarios, logits = {}, {}, {}
    manifest = completion = None
    with open(path) as stream:
        for line in stream:
            if len(line) > 16 * 1024 * 1024:
                raise ValueError("capture row budget exceeded")
            row = json.loads(line)
            if completion is not None:
                raise ValueError("data after completion")
            kind = row["kind"]
            if kind == "manifest":
                if manifest is not None or groups or logits:
                    raise ValueError("misplaced manifest")
                manifest = row
                if row["schema"] != "alc-observations.v1" or not row["reference_execution"]:
                    raise ValueError("unsupported observation contract")
                if (row.get("layout") not in ("qwen2-qwen3-single-token-reference.v1", "qwen2-qwen3-endpoint-reference.v1") or
                        not isinstance(row.get("disabled"), bool) or
                        type(row.get("width")) is not int or not 1 <= row["width"] <= 65536 or
                        not row.get("layers") or len(set(row["layers"])) != len(row["layers"]) or
                        any(type(layer) is not int or layer < 0 for layer in row["layers"])):
                    raise ValueError("invalid capture manifest")
                maximum = row.get("max_prompt_tokens", 64)
                if type(maximum) is not int or not 1 <= maximum <= 4096:
                    raise ValueError("invalid prompt token bound")
            elif manifest is None:
                raise ValueError("manifest required first")
            elif kind in ("observation", "logits"):
                scenario, split = row["scenario"], row["split"]
                if split not in ("train", "discovery", "calibration", "validation", "evaluation"):
                    raise ValueError("unknown split")
                if scenario in scenarios and scenarios[scenario] != split:
                    raise ValueError("scenario leakage across splits")
                scenarios[scenario] = split
                if kind == "logits":
                    if scenario in logits:
                        raise ValueError("duplicate logits")
                    values = np.asarray(row["values"], dtype=np.float64)
                    if values.ndim != 1 or not np.isfinite(values).all():
                        raise ValueError("invalid logits")
                    logits[scenario] = (row["position"], values)
                else:
                    if row["layer"] not in manifest["layers"] or row["operation"] not in ("attention", "ffn"):
                        raise ValueError("unknown capture boundary")
                    if row["sequence"] != 0 or row["position"] < 0:
                        raise ValueError("unsupported sequence/position")
                    arrays = [np.asarray(row[key], dtype=np.float64) for key in ("before", "after", "delta")]
                    if any(a.shape != (manifest["width"],) or not np.isfinite(a).all() for a in arrays):
                        raise ValueError("invalid activation shape/value")
                    if not np.allclose(arrays[1] - arrays[0], arrays[2], atol=1e-5, rtol=1e-5):
                        raise ValueError("inconsistent residual")
                    groups.setdefault((row["layer"], row["operation"]), []).append(row)
            elif kind == "completion":
                completion = row
            else:
                raise ValueError("unknown record")
    if manifest is None or completion is None or completion["scenarios"] != len(logits):
        raise ValueError("incomplete capture")
    for rows in groups.values():
        keys = [(r["scenario"], r["position"]) for r in rows]
        if len(set(keys)) != len(keys):
            raise ValueError("duplicate activation")
    expected_groups = {(layer, op) for layer in manifest["layers"] for op in ("attention", "ffn")}
    expected_positions = set()
    for scenario, (last, _) in logits.items():
        if type(last) is not int or not 0 <= last < manifest.get("max_prompt_tokens", 64):
            raise ValueError("invalid endpoint position")
        positions = [last] if manifest['layout'] == 'qwen2-qwen3-endpoint-reference.v1' else range(last + 1)
        expected_positions.update((scenario, pos) for pos in positions)
    if manifest["disabled"]:
        if groups:
            raise ValueError("disabled capture contains activations")
    else:
        if set(groups) != expected_groups:
            raise ValueError("missing capture boundary")
        tokens = {}; prefixes = {}
        for rows in groups.values():
            if {(r["scenario"], r["position"]) for r in rows} != expected_positions:
                raise ValueError("missing capture position")
            for row in rows:
                key = (row["scenario"], row["position"])
                if type(row["token"]) is not int or row["token"] < 0 or tokens.get(key, row["token"]) != row["token"]:
                    raise ValueError("unaligned token identity")
                tokens[key] = row["token"]
                if manifest['layout'] == 'qwen2-qwen3-endpoint-reference.v1':
                    prefix = row.get('prefix_tokens')
                    if (not isinstance(prefix, list) or len(prefix) != row['position'] + 1 or
                            any(type(token) is not int or token < 0 for token in prefix) or prefix[-1] != row['token'] or
                            (row['scenario'] in prefixes and prefixes[row['scenario']] != prefix)):
                        raise ValueError('invalid endpoint prefix identity')
                    prefixes[row['scenario']] = prefix
        for layer in manifest["layers"]:
            before_ffn = {(r["scenario"], r["position"]): r["before"] for r in groups[layer, "ffn"]}
            for row in groups[layer, "attention"]:
                if not np.allclose(row["after"], before_ffn[row["scenario"], row["position"]], atol=1e-5, rtol=1e-5):
                    raise ValueError("unaligned attention/FFN boundary")
    return manifest, groups, logits

def source_run(root):
    provenance = json.loads((root / "provenance.json").read_text())
    if provenance["status"] != "complete" or digest(root / "observed.jsonl") != provenance["captures"]["observed"]:
        raise ValueError("incomplete or changed source capture")
    manifest, groups, _ = load(root / "observed.jsonl")
    return provenance, manifest, groups

def _capture_rows(root):
    provenance, manifest, groups = source_run(root)
    endpoints = {}
    for (layer, op), rows in groups.items():
        if op == "ffn":
            for row in rows:
                key = (layer, row["scenario"])
                if key not in endpoints or row["position"] > endpoints[key]["position"]:
                    endpoints[key] = row
    return provenance, manifest, groups, endpoints

@lru_cache(maxsize=2)
def capture_rows(root):
    return _capture_rows(root)



@dataclass(frozen=True)
class ReferenceCapture:
    manifest: dict
    records: dict


def read_reference_capture(capture_root, layer, model_sha256, *, fresh=False):
    provenance, manifest, groups, endpoints = (_capture_rows(capture_root) if fresh else capture_rows(capture_root))
    if provenance['model_sha256'] != model_sha256:
        raise ValueError('capture model mismatch')
    records = {}
    for (observed_layer, scenario), row in endpoints.items():
        if observed_layer != layer:
            continue
        records[scenario] = {'row': row, 'state': np.array(row['after']),
            'tokens': row['prefix_tokens'] if 'prefix_tokens' in row else [r['token'] for r in sorted(groups[layer, 'ffn'], key=lambda r: r['position']) if r['scenario'] == scenario]}
    return ReferenceCapture(manifest, records)
