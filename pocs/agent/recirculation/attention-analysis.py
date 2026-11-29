#!/usr/bin/env python3
"""Freeze a read anchor from development attention only; summarize locked evaluation.

Attention is observational evidence, restoration is a local intervention, and neither
establishes a general retrieval circuit. Never select using held-out margins.
"""
import argparse
import csv
import gzip
import hashlib
import json
import math
import statistics
import random
from pathlib import Path


def rows(path):
    return [r for r in map(json.loads, Path(path).read_text().splitlines())
            if r.get("event") == "attention_study"]


def validate_observations(arm):
    seen = set()
    for row in arm["attention"]:
        key = (row["query_position"],row.get("pass", "A"))
        if key in seen or key[1] not in ("A", "B"):
            raise ValueError("Duplicate or unknown attention pass")
        seen.add(key)
        if len(row["heads"]) != 16 or {h["query_head"] for h in row["heads"]} != set(range(16)):
            raise ValueError("Incomplete Qwen3 attention heads")
        for h in row["heads"]:
            if h["kv_head"] != h["query_head"] // 2 or not math.isfinite(h["entropy"]):
                raise ValueError("Invalid attention head metadata")
            positions = set()
            for e in h["entries"]:
                if e["position"] in positions or not 0 <= e["position"] <= row["query_position"] or not 0 <= e["probability"] <= 1:
                    raise ValueError("Invalid focus-position observation")
                positions.add(e["position"])
            if sum(e["probability"] for e in h["entries"]) > 1.0001:
                raise ValueError("Focus mass exceeds full row mass")
    if not any(kind == "A" for _,kind in seen):
        raise ValueError("Missing exposed Pass A observations")


def select(records):
    if len(records) != 12 or len({r["case_id"] for r in records}) != 12:
        raise ValueError("Expected exactly twelve unique development cases")
    scores = {"entity": [], "question_start": []}
    for r in records:
        if (r["source"],r["destination"],r["anchor"]) != (7,2,"write") or len(r["arms"]) != 1 or r["arms"][0]["arm"] != "baseline":
            raise ValueError("Development selection requires the declared baseline-only profile")
        validate_observations(r["arms"][0])
        if r["phase"] != "observe" or not r["observation_checked"] or r["flash_attention"]:
            raise ValueError("Invalid development observation profile")
        for name, key in (("entity", "entity_position"), ("question_start", "question_start")):
            matches = [a for a in r["arms"][0]["attention"]
                       if a["query_position"] == r[key] and a.get("pass", "A") == "A"]
            if len(matches) != 1:
                raise ValueError("Missing or duplicate anchor capture")
            scores[name].append(statistics.mean(sum(e["probability"] for e in h["entries"] if e["position"] in (r["old_position"], r["write_position"]))
                                               for h in matches[0]["heads"]))
    means = {k: statistics.mean(v) for k, v in scores.items()}
    return {"schema": "attention-selection.v1", "read_anchor": max(means, key=means.get),
            "candidate_scores": means, "selection_signal": "baseline attention only",
            "holdout_used": False, "case_ids": sorted(r["case_id"] for r in records)}


def summarize(records):
    if len(records) != 72 or len({(r["case_id"], r["source"], r["destination"], r["anchor"]) for r in records}) != 72:
        raise ValueError("Expected seventy-two unique evaluation cells")
    groups = {}
    cases = []
    for r in records:
        if r["phase"] != "evaluate" or r["flash_attention"] or not all(r[k] for k in ("observation_checked", "identity_checked", "norm_matched")):
            raise ValueError("Evaluation correctness gate failed")
        for arm in r["arms"]:
            validate_observations(arm)
        a = {a["arm"]: a for a in r["arms"]}
        expected = {"baseline", "identity", "control", "recirculation"}
        if r["anchor"] == "write":
            expected |= {"restore_k", "restore_v", "restore_both"}
        if set(a) != expected or len(r["arms"]) != len(expected):
            raise ValueError("Unexpected intervention arms")
        gain = a["recirculation"]["margin"] - a["baseline"]["margin"]
        specific = a["recirculation"]["margin"] - a["control"]["margin"]
        key = f'{r["source"]}->{r["destination"]}/{r["anchor"]}'
        groups.setdefault(key, []).append((gain, specific))
        cases.append({"case_id": r["case_id"], "configuration": key, "gain": gain,
                      "baseline_margin": a["baseline"]["margin"], "recirculation_margin": a["recirculation"]["margin"],
                      "specific": specific, "restoration_removed_effect": {
                          k: a["recirculation"]["margin"] - a[k]["margin"]
                          for k in ("restore_k", "restore_v", "restore_both") if k in a}})
    for case_id in {r["case_id"] for r in records}:
        cells = {(r["source"],r["destination"],r["anchor"]) for r in records if r["case_id"] == case_id}
        if cells != {(s,d,t) for s,d in ((7,2),(11,4)) for t in ("write","read","late")}:
            raise ValueError("Unexpected frozen matrix")
    summary = {k: {"n": len(v), "mean_gain": statistics.mean(x[0] for x in v),
                   "median_gain": statistics.median(x[0] for x in v),
                   "regressions": sum(x[0] < 0 for x in v),
                   "improvements": sum(x[0] > 0 for x in v),
                   "unchanged": sum(x[0] == 0 for x in v),
                   "mean_specific": statistics.mean(x[1] for x in v)} for k, v in groups.items()}
    timing = {}
    for pair in ("7->2", "11->4"):
        by_case = {}
        for c in cases:
            configuration,anchor = c["configuration"].split("/")
            if configuration == pair:
                by_case.setdefault(c["case_id"], {})[anchor] = c
        for other in ("write", "late"):
            differences = [c["read"]["gain"] - c[other]["gain"] for c in by_case.values()]
            timing[pair + "/read-minus-" + other] = paired_statistics(differences)
    attention = []
    paths = []
    identity_attention_max = 0.
    cache_sanity = dict(full_vs_v=0., full_vs_k=0., k_vs_both=0.)
    for r in records:
        arms = {a["arm"]: a for a in r["arms"]}
        if r["anchor"] == "write":
            def focus(name):
                return {(row["query_position"],h["query_head"],e["position"]):e["probability"]
                        for row in arms[name]["attention"] if row.get("pass", "A") == "A"
                        for h in row["heads"] for e in h["entries"]}
            full,keys,values,both = [focus(name) for name in ("recirculation","restore_k","restore_v","restore_both")]
            cache_sanity["full_vs_v"] = max(cache_sanity["full_vs_v"], max(abs(full[x]-values[x]) for x in full))
            cache_sanity["full_vs_k"] = max(cache_sanity["full_vs_k"], max(abs(full[x]-keys[x]) for x in full))
            cache_sanity["k_vs_both"] = max(cache_sanity["k_vs_both"], max(abs(keys[x]-both[x]) for x in full))
            def read_mass(arm, position):
                matches = [row for row in arm["attention"] if row["query_position"] == r["read_position"] and row.get("pass", "A") == "A"]
                if len(matches) != 1:
                    raise ValueError("Missing read-position observation")
                return statistics.mean(sum(e["probability"] for e in h["entries"] if e["position"] == position) for h in matches[0]["heads"])
            for name in ("restore_k", "restore_v", "restore_both"):
                paths.append({"case_id": r["case_id"], "source": r["source"], "destination": r["destination"],
                    "restoration": name,
                    "removed_margin_effect": arms["recirculation"]["margin"] - arms[name]["margin"],
                    "full_minus_restored_write_attention": read_mass(arms["recirculation"],r["write_position"]) - read_mass(arms[name],r["write_position"]),
                    "full_minus_restored_old_attention": read_mass(arms["recirculation"],r["old_position"]) - read_mass(arms[name],r["old_position"])})
        baseline = {(row["query_position"], h["query_head"]): h
                    for row in arms["baseline"]["attention"] if row.get("pass", "A") == "A"
                    for h in row["heads"]}
        for name, arm in arms.items():
            for row in arm["attention"]:
                if row.get("pass", "A") != "A":
                    continue  # Internal Pass B is retained in raw trace, never pooled with A.
                for h in row["heads"]:
                    base = baseline[(row["query_position"], h["query_head"])]
                    mass = lambda head, position: sum(e["probability"] for e in head["entries"] if e["position"] == position)
                    if name == "identity":
                        identity_attention_max = max(identity_attention_max, abs(h["entropy"] - base["entropy"]),
                            *(abs(mass(h,position) - mass(base,position)) for position in (r["old_position"],r["write_position"])))
                    attention.append({"case_id": r["case_id"], "source": r["source"], "destination": r["destination"],
                        "anchor": r["anchor"], "arm": name, "query_position": row["query_position"],
                        "query_head": h["query_head"], "kv_head": h["kv_head"],
                        "old_mass_change": mass(h,r["old_position"]) - mass(base,r["old_position"]),
                        "write_mass_change": mass(h,r["write_position"]) - mass(base,r["write_position"]),
                        "entropy_change": h["entropy"] - base["entropy"]})
    if identity_attention_max > 1e-4:
        raise ValueError("Identity changes primary attention observations")
    for key, values in groups.items():
        summary[key]["paired_gain"] = paired_statistics([v[0] for v in values])
        summary[key]["paired_specific"] = paired_statistics([v[1] for v in values])
    return {"schema": "attention-report.v1", "summary": summary, "cases": cases,
            "cache_restoration_focus_probability_max_differences": cache_sanity, "identity_attention_max_difference": identity_attention_max, "paired_timing": timing, "attention_changes": attention, "restoration_read_paths": paths,
            "total_cell_seconds": sum(r["wall_us"] for r in records)/1e6,
            "interpretation": "Diagnostic mapping; no holdout selection or promotion."}


def paired_statistics(values):
    # Resample cases, never individual heads/tokens. Exploratory pointwise CIs;
    # no multiple-comparison correction or claim of a selected winning cell.
    rng = random.Random(20261129)
    sample = sorted(statistics.mean(rng.choices(values, k=len(values))) for _ in range(2000))
    return {"mean": statistics.mean(values), "median": statistics.median(values),
            "bootstrap_95": [sample[49],sample[1949]], "n": len(values)}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("stage", choices=["select", "report"])
    p.add_argument("trace")
    p.add_argument("output")
    p.add_argument("--selection-file")
    args = p.parse_args()
    records = rows(args.trace)
    if args.stage == "report":
        if not args.selection_file:
            raise ValueError("Report requires the frozen selection file")
        selection = json.loads(Path(args.selection_file).read_text())
        if selection["holdout_used"] or selection["read_anchor"] not in ("entity", "question_start"):
            raise ValueError("Invalid frozen read rule")
        key = "entity_position" if selection["read_anchor"] == "entity" else "question_start"
        if any(r["read_position"] != r[key] for r in records):
            raise ValueError("Evaluation changed the selected read rule")
    result = (select if args.stage == "select" else summarize)(records)
    if args.stage == "report":
        result["selection_sha256"] = hashlib.sha256(Path(args.selection_file).read_bytes()).hexdigest()
        metadata = {r["id"]: r for r in map(json.loads, (Path(__file__).parent / "data" / "attention-evaluation.jsonl").read_text().splitlines())}
        strata = {}
        for c in result["cases"]:
            c.update({k: metadata[c["case_id"]][k] for k in ("operation", "language", "template", "family")})
            strata.setdefault(c["configuration"] + "/" + c["operation"], []).append(c["gain"])
        result["operation_summary"] = {k: dict(paired_statistics(v), regressions=sum(x<0 for x in v), improvements=sum(x>0 for x in v)) for k,v in strata.items()}
    manifest_path = Path(__file__).parent / "data" / "attention-manifest.json"
    manifest = json.loads(manifest_path.read_text())
    split = "development" if args.stage == "select" else "evaluation"
    if set(result.get("case_ids", [c["case_id"] for c in result.get("cases", [])])) != set(manifest["splits"][split]["cases"]):
        raise ValueError("Trace case identities do not match frozen manifest")
    data = manifest_path.parent / manifest["splits"][split]["file"]
    if hashlib.sha256(data.read_bytes()).hexdigest() != manifest["splits"][split]["sha256"]:
        raise ValueError("Frozen dataset hash mismatch")
    result["data_sha256"] = manifest["splits"][split]["sha256"]
    result["manifest_sha256"] = hashlib.sha256(manifest_path.read_bytes()).hexdigest()
    result["trace_sha256"] = hashlib.sha256(Path(args.trace).read_bytes()).hexdigest()
    output = Path(args.output)
    if args.stage == "report":
        attention_path = output.with_suffix(".attention.csv.gz")
        values = result.pop("attention_changes")
        with gzip.open(attention_path, "wt", newline="") as stream:
            writer = csv.DictWriter(stream, fieldnames=list(values[0]), lineterminator="\n")
            writer.writeheader()
            writer.writerows(values)
        case_path = output.with_suffix(".cases.csv")
        with case_path.open("w", newline="") as stream:
            fields = ["case_id", "configuration", "operation", "language", "template", "family", "baseline_margin", "recirculation_margin", "gain", "specific", "restore_k", "restore_v", "restore_both"]
            writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
            writer.writeheader()
            for case in result["cases"]:
                row = {k: case[k] for k in fields if k in case}
                row.update(case["restoration_removed_effect"])
                writer.writerow(row)
        result["attention_table"] = {"file": attention_path.name, "rows": len(values),
            "sha256": hashlib.sha256(attention_path.read_bytes()).hexdigest()}
        result["case_table"] = {"file": case_path.name, "rows": len(result["cases"]),
            "sha256": hashlib.sha256(case_path.read_bytes()).hexdigest()}
    output.write_text(json.dumps(result, indent=2) + "\n")
    if args.stage == "report":
        text = ["# Attention read-opportunity evaluation", "",
                "Twelve cases; two fixed pairs; three fixed anchors. Exploratory diagnostic mapping, without holdout selection.", "",
                "| Pair / anchor | Mean gain | Median gain | Regressions | Mean vs control |",
                "| --- | ---: | ---: | ---: | ---: |"]
        for key, group in result["summary"].items():
            text.append(f"| {key} | {group['mean_gain']:+.6f} | {group['median_gain']:+.6f} | {group['regressions']}/12 | {group['mean_specific']:+.6f} |")
        text += ["", "## Paired timing differences", "",
                 "Intervals resample cases and are pointwise, exploratory and uncorrected for multiple comparisons.", "",
                 "| Comparison | Mean | Median | Bootstrap 95% interval |",
                 "| --- | ---: | ---: | --- |"]
        for key, group in result["paired_timing"].items():
            lo,hi = group['bootstrap_95']
            text.append(f"| {key} | {group['mean']:+.6f} | {group['median']:+.6f} | [{lo:+.6f}, {hi:+.6f}] |")
        text += ["", "## Write-position restoration at cache layer 16", "",
                 "Removed effect = full margin minus restored margin. This is not an explained fraction or proof of an addressing circuit.", "",
                 "| Pair / component | Mean removed margin effect | Positive cases | Mean write-attention difference at read |",
                 "| --- | ---: | ---: | ---: |"]
        for source,destination in ((7,2),(11,4)):
            for name in ("restore_k", "restore_v", "restore_both"):
                group = [r for r in result["restoration_read_paths"] if r["source"]==source and r["destination"]==destination and r["restoration"]==name]
                removed = [r["removed_margin_effect"] for r in group]
                mass = statistics.mean(r["full_minus_restored_write_attention"] for r in group)
                text.append(f"| {source}->{destination}/{name} | {statistics.mean(removed):+.6f} | {sum(x>0 for x in removed)}/12 | {mass:+.6f} |")
        text += ["", f"Summed cell wall time: {result['total_cell_seconds']:.1f} seconds, including instrumentation and validation; not an isolated benchmark.", "",
                 "All per-case outcomes and per-head A-pass observations are retained in the CSV sidecars. Raw traces retain internal Pass B separately.", ""]
        output.with_suffix(".md").write_text("\n".join(text))


if __name__ == "__main__":
    main()
