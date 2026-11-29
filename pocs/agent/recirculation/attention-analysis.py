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


def trace_bytes(path):
    opener = gzip.open if str(path).endswith(".gz") else open
    with opener(path, "rb") as stream:
        data = stream.read(64 * 1024 * 1024 + 1)
    if len(data) > 64 * 1024 * 1024:
        raise ValueError("Attention trace exceeds the offline analysis budget")
    return data


def rows(path):
    return [r for r in map(json.loads, trace_bytes(path).splitlines())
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



def signed_summary(values):
    return {"n": len(values), "mean": statistics.mean(values), "median": statistics.median(values),
            "positive": sum(x > 0 for x in values), "negative": sum(x < 0 for x in values),
            "zero": sum(x == 0 for x in values), "min": min(values), "max": max(values)}


def association(xs, ys):
    # Shared-margin algebra and outcome-defined subgroups are not independent causal tests.
    if len(xs) < 3:
        return {"n": len(xs), "pearson": None, "reason": "fewer than three cases"}
    cx = [x-statistics.mean(xs) for x in xs]
    cy = [y-statistics.mean(ys) for y in ys]
    norm = math.sqrt(sum(x*x for x in cx)*sum(y*y for y in cy))
    return {"n": len(xs), "pearson": sum(x*y for x,y in zip(cx,cy))/norm if norm else None,
            "reason": None if norm else "constant variable"}


def span_tokens(inventory, text, within=None):
    prompt = inventory["prompt"].encode("utf-8")
    needle = text.encode("utf-8")
    begin,end = 0,len(prompt)
    if within is not None:
        container = within.encode("utf-8")
        begin = prompt.find(container)
        if not container or begin < 0 or prompt.find(container,begin+len(container)) >= 0:
            raise ValueError("Missing or ambiguous containing span")
        end = begin+len(container)
    start = prompt.find(needle,begin,end)
    if not needle or start < 0 or prompt.find(needle,start+len(needle),end) >= 0:
        raise ValueError("Missing or ambiguous semantic span")
    lengths = inventory["token_byte_lengths"]
    if len(lengths) != len(inventory["token_ids"]) or any(n < 0 for n in lengths) or sum(lengths) != len(prompt):
        raise ValueError("Token inventory does not round-trip to prompt bytes")
    cursor = 0
    result = []
    for i,length in enumerate(lengths):
        if cursor < start+len(needle) and cursor+length > start:
            result.append(i)
        cursor += length
    if not result:
        raise ValueError("Empty semantic token mask")
    return result



def mechanism_effects(margins):
    names = ("baseline","recirculation","restore_k","restore_v","restore_both")
    if any(not math.isfinite(margins[name]) for name in names):
        raise ValueError("Non-finite mechanism margin")
    result = {"G":margins["recirculation"]-margins["baseline"]}
    result.update({key:margins["recirculation"]-margins[name] for key,name in
                   (("E_K","restore_k"),("E_V","restore_v"),("E_KV","restore_both"))})
    result["J"] = result["E_KV"]-result["E_K"]-result["E_V"]
    return result


def mechanism_cases(records, metadata, inventories, expected_cases=12):
    """Describe every frozen 7->2/write case; endpoints never stand in for full spans."""
    selected = [r for r in records if (r["source"],r["destination"],r["anchor"]) == (7,2,"write")]
    if len(selected) != expected_cases or {r["case_id"] for r in selected} != set(metadata):
        raise ValueError("Unexpected fixed 7->2/write case coverage")
    cases,heads = [],[]
    for r in selected:
        case_id = r["case_id"]
        spec = metadata[case_id]
        inv = inventories[case_id]
        binding = span_tokens(inv,spec["old_state_text"])
        action = span_tokens(inv,spec["update_text"])
        question = span_tokens(inv,spec["question_text"])
        entity = span_tokens(inv,spec["entity_text"],within=spec["question_text"])
        if r["position"] != r["write_position"] or r["read_position"] != r["entity_position"] or r["entity_position"] != entity[-1] or r["old_position"] != binding[-1] or r["write_position"] != action[-1] or r["question_start"] != question[0] or not r["write_position"] < r["read_position"]:
            raise ValueError("Semantic anchors differ from the recorded token inventory")
        arms = {a["arm"]: a for a in r["arms"]}
        required = {"baseline","identity","control","recirculation","restore_k","restore_v","restore_both"}
        if len(r["arms"]) != len(required) or set(arms) != required:
            raise ValueError("Missing or duplicate restoration in the same experiment record")
        observed = {}
        for name,arm in arms.items():
            validate_observations(arm)
            calculated = sum(arm["expected_logprobs"])-sum(arm["incorrect_logprobs"])
            if not math.isfinite(arm["margin"]) or abs(calculated-arm["margin"]) > 1e-9:
                raise ValueError("Inconsistent continuation margin")
            query = [row for row in arm["attention"] if row.get("pass","A") == "A" and row["query_position"] == r["read_position"]]
            if len(query) != 1 or query[0]["layer"] != 16:
                raise ValueError("Missing matched Pass A read at layer 16")
            observed[name] = {h["query_head"]: h for h in query[0]["heads"]}
        m = {name: arm["margin"] for name,arm in arms.items()}
        effects = mechanism_effects(m)
        gain = effects.pop("G")
        per_head = []
        common_positions = None
        for head in range(16):
            values = {name: {e["position"]:e["probability"] for e in observed[name][head]["entries"]} for name in arms}
            positions = set(values["baseline"])
            if any(set(v) != positions for v in values.values()) or not {r["old_position"],r["write_position"]} <= positions:
                raise ValueError("Attention comparisons require identical available token masks")
            common_positions = positions if common_positions is None else common_positions & positions
            entry = {"case_id": case_id, "operation": spec["operation"], "query_position": r["read_position"],
                     "head": head, "kv_head": head//2, "old_position": r["old_position"], "write_position": r["write_position"]}
            for mask,position in (("old",r["old_position"]),("action",r["write_position"])):
                for comparison,name in (("delta", "baseline"),("k_removed","restore_k"),("v_removed","restore_v"),("kv_removed","restore_both")):
                    entry[f"{mask}_{comparison}"] = values["recirculation"][position]-values[name][position]
            per_head.append(entry)
        mean = {key: statistics.mean(h[key] for h in per_head) for key in per_head[0] if key.startswith(("old_","action_")) and key != "old_position"}
        # Compare keys, not exported entry order, for the exact same head/query/mask.
        v_max = max(abs({e["position"]:e["probability"] for e in observed["recirculation"][h]["entries"]}[p] -
                        {e["position"]:e["probability"] for e in observed["restore_v"][h]["entries"]}[p]) for h in range(16) for p in common_positions)
        coverage = {name: {"required_tokens": mask, "available_tokens": sorted(set(mask)&common_positions),
                           "full_mask_available": set(mask) <= common_positions}
                    for name,mask in (("old_binding",binding),("action",action))}
        role = {"retrieval":"target_inspection_without_move","update":"relevant_target_update","distractor":"distractor_update"}[spec["operation"]]
        item = {"case_id": case_id, "operation": spec["operation"], "language": spec["language"], "template": spec["template"],
                "family": spec["family"], "margins": m, "G": gain, **effects,
                "specific_gain": m["recirculation"]-m["control"], "outcome_group": "improved" if gain > 0 else "worsened" if gain < 0 else "unchanged",
                "attention": mean, "v_restoration_focus_max_difference": v_max,
                "v_restoration_entropy_max_difference": max(abs(observed["recirculation"][h]["entropy"]-observed["restore_v"][h]["entropy"]) for h in range(16)),
                "v_restoration_top_entries_identical": all(observed["recirculation"][h]["top"] == observed["restore_v"][h]["top"] for h in range(16)),
                "query_position": r["read_position"], "old_position": r["old_position"], "write_position": r["write_position"],
                "action_role": role, "coverage": coverage,
                "source_availability": {"target_old_binding":"endpoint_only",
                    "target_update":"endpoint_only" if spec["operation"] == "update" else "not_present_in_input",
                    "distractor_update":"endpoint_only" if spec["operation"] == "distractor" else "not_present_in_input"},
                "target_update_endpoint": r["write_position"] if spec["operation"] == "update" else None,
                "distractor_update_endpoint": r["write_position"] if spec["operation"] == "distractor" else None,
                "eliminates_positive_gain": {name: gain > 0 and m[name] <= m["baseline"] for name in ("restore_k","restore_v","restore_both")}}
        cases.append(item)
        heads.extend(per_head)
    return cases,heads


def mechanism_groups(cases):
    groups = {"all":cases}
    groups.update({op:[c for c in cases if c["operation"] == op] for op in ("retrieval","update","distractor")})
    groups.update({outcome:[c for c in cases if c["outcome_group"] == outcome] for outcome in ("improved","worsened","unchanged")})
    result = {}
    for name,group in groups.items():
        if not group:
            result[name] = {"n":0,"summary":None,"reason":"no cases; not silently omitted"}
            continue
        values = {key:[c[key] for c in group] for key in ("G","E_K","E_V","E_KV","J")}
        correlations = {"G_vs_"+key:association(values["G"],values[key]) for key in ("E_K","E_V","E_KV","J")}
        correlations.update({"G_vs_"+key:association(values["G"],[c["attention"][key] for c in group]) for key in ("old_delta","action_delta")})
        correlations["E_K_vs_action_k_removed"] = association(values["E_K"],[c["attention"]["action_k_removed"] for c in group])
        result[name] = {"n":len(group), "summary":{k:signed_summary(v) for k,v in values.items()}, "associations":correlations,
                        "positive_G_cases":sum(c["G"]>0 for c in group),
                        "E_positive_in_positive_G":{k:sum(c["G"]>0 and c[k]>0 for c in group) for k in ("E_K","E_V","E_KV")},
                        "positive_gain_eliminated":{k:sum(c["eliminates_positive_gain"][k] for c in group) for k in ("restore_k","restore_v","restore_both")},
                        "attention_summary":{k:signed_summary([c["attention"][k] for c in group]) for k in ("old_delta","action_delta","action_k_removed","action_v_removed")}}
    return result


def mechanism_report(args):
    if not args.reference_report or not args.selection_file:
        raise ValueError("Mechanism analysis requires the original report and frozen selection")
    raw = trace_bytes(args.trace)
    events = [json.loads(line) for line in raw.splitlines()]
    reference = json.loads(Path(args.reference_report).read_text())
    selection = json.loads(Path(args.selection_file).read_text())
    root = Path(__file__).parent
    manifest_path = root / "data/attention-manifest.json"
    manifest = json.loads(manifest_path.read_text())
    data_path = manifest_path.parent / manifest["splits"]["evaluation"]["file"]
    hashes = {"trace_sha256":hashlib.sha256(raw).hexdigest(),"data_sha256":hashlib.sha256(data_path.read_bytes()).hexdigest(),
              "manifest_sha256":hashlib.sha256(manifest_path.read_bytes()).hexdigest(),
              "selection_sha256":hashlib.sha256(Path(args.selection_file).read_bytes()).hexdigest()}
    if any(reference.get(k) != v for k,v in hashes.items()) or hashes["data_sha256"] != manifest["splits"]["evaluation"]["sha256"]:
        raise ValueError("Trace/data/manifest/selection identities differ from the recorded evaluation")
    configs = [e for e in events if e["event"] == "configuration"]
    if len(configs) != 1 or any(configs[0].get(k) != v for k,v in {"experiment_mode":"attention-study","backend":"CPU","threads":1,"beta":1,"extra_passes":1}.items()) or abs(configs[0]["alpha"]-.03)>1e-8:
        raise ValueError("Unexpected recorded inference configuration")
    if selection["holdout_used"] or selection["read_anchor"] != "entity":
        raise ValueError("Expected the original frozen entity read anchor")
    records = [e for e in events if e["event"] == "attention_study"]
    # Reuse the full-map correctness validator before narrowing the diagnosis.
    checked = summarize(records)
    if {c["case_id"] for c in checked["cases"]} != set(manifest["splits"]["evaluation"]["cases"]):
        raise ValueError("Unexpected evaluation case identities")
    token_events = [e for e in events if e["event"] == "attention_tokens"]
    inventories = {e["case_id"]:e for e in token_events}
    if len(token_events) != 12 or len(inventories) != 12:
        raise ValueError("Missing or duplicate token inventory")
    metadata = {r["id"]:r for r in map(json.loads,data_path.read_text().splitlines()) if r["task_type"] == "object_location"}
    cases,heads = mechanism_cases(records,metadata,inventories)
    previous = {c["case_id"]:c for c in reference["cases"] if c["configuration"] == "7->2/write"}
    if set(previous) != set(metadata):
        raise ValueError("Original report is missing a fixed-arm case")
    for c in cases:
        before = previous[c["case_id"]]
        comparisons = [(c["G"],before["gain"]),(c["specific_gain"],before["specific"]),
                       (c["margins"]["baseline"],before["baseline_margin"]),(c["margins"]["recirculation"],before["recirculation_margin"])]
        comparisons += [(c[key],before["restoration_removed_effect"][arm]) for key,arm in
                        (("E_K","restore_k"),("E_V","restore_v"),("E_KV","restore_both"))]
        if any(abs(a-b)>1e-9 for a,b in comparisons):
            raise ValueError("Reanalysis differs from original per-case behavior")
    report = {"schema":"attention-mechanism.v1", "status":"exploratory reanalysis of the same twelve cases; no new inference",
              "configuration":{"source":7,"destination":2,"anchor":"write","alpha":.03,"beta":1,"cache_layer":16,"read_rule":"entity","heads":"all sixteen, equal weight"},
              "provenance":hashes, "definitions":{"G":"M_R-M_0","E_K":"M_R-M_K","E_V":"M_R-M_V","E_KV":"M_R-M_KV","J":"E_KV-E_K-E_V"},
              "coverage_limit":"Only endpoint masks are complete. Full semantic spans and complete row identity are not inferred from top-three attention entries or entropy.",
              "v_observation_sanity":{"max_focus_probability_difference":max(c["v_restoration_focus_max_difference"] for c in cases),
                  "max_entropy_difference":max(c["v_restoration_entropy_max_difference"] for c in cases),
                  "top_entries_identical_all_cases":all(c["v_restoration_top_entries_identical"] for c in cases)},
              "groups":mechanism_groups(cases), "cases":cases}
    report["provenance"]["reference_report_sha256"] = hashlib.sha256(Path(args.reference_report).read_bytes()).hexdigest()
    report["provenance"]["analysis_sha256"] = hashlib.sha256(Path(__file__).read_bytes()).hexdigest()
    report["provenance"]["prospective_protocol_sha256"] = hashlib.sha256((root / "attention-mechanism-protocol.md").read_bytes()).hexdigest()
    report["recorded_runtime"] = {key:configs[0][key] for key in ("source_revision","source_snapshot","backend","threads","model","model_bytes","extra_passes")}
    output = Path(args.output)
    output.write_text(json.dumps(report,indent=2)+"\n")
    flat = [{k:c[k] for k in ("case_id","operation","language","template","family","G","E_K","E_V","E_KV","J","specific_gain","outcome_group","action_role")}
            | {"M_"+name:value for name,value in c["margins"].items()} | c["attention"] for c in cases]
    for name,table in (("cases",flat),("heads",heads)):
        with output.with_suffix("."+name+".csv").open("w",newline="") as stream:
            writer = csv.DictWriter(stream,fieldnames=list(table[0]),lineterminator="\n")
            writer.writeheader()
            writer.writerows(table)
    write_mechanism_markdown(output.with_suffix(".md"),report)


def write_mechanism_markdown(path, report):
    lines = ["# K/V mechanism reanalysis: frozen 7 -> 2 / write", "",
             "Exploratory reuse of the same twelve cases. No new model runs, layer/dose/anchor selection or production changes.", "",
             "## A. Overall effect", "",
             "G = M_R - M_0; E_K = M_R - M_K; E_V = M_R - M_V; E_KV = M_R - M_KV; J = E_KV - E_K - E_V.", "",
             "E > 0 only means restoration lowers the margin relative to full recirculation. Always inspect G too.", "",
             "| Group | n | G mean | G median | Improved / worsened / unchanged |", "| --- | ---: | ---: | ---: | --- |"]
    for name in ("all","retrieval","update","distractor","improved","worsened"):
        group = report["groups"][name]
        g = group["summary"]["G"]
        lines.append(f"| {name} | {group['n']} | {g['mean']:+.6f} | {g['median']:+.6f} | {g['positive']} / {g['negative']} / {g['zero']} |")
    lines += ["", "## B. Operation and source coverage", "",
              "The old-state endpoint and action endpoint are present for every matched head/query/arm. Full binding/action token spans are not available.",
              "The action endpoint is a relevant target update only in update cases, a distractor update in distractor cases, and an inspection without movement in retrieval cases.",
              "No missing mask is reconstructed from truncated top-three positions. No best head is selected. The query is the same frozen entity endpoint and all sixteen heads have equal weight.", "",
              "## C-E. K, V and joint restoration", "",
              "| Operation | Metric | Mean | Median | Positive / negative / zero |", "| --- | --- | ---: | ---: | --- |"]
    for name in ("all","retrieval","update","distractor","improved","worsened"):
        for key in ("E_K","E_V","E_KV","J"):
            g = report["groups"][name]["summary"][key]
            lines.append(f"| {name} | {key} | {g['mean']:+.6f} | {g['median']:+.6f} | {g['positive']} / {g['negative']} / {g['zero']} |")
    lines += ["", "Positive J means joint restoration lowers the margin more than the sum of separate restoration effects; negative J means less. No ratio normalization is used.", "",
              "| Operation | Positive G cases | K lowers margin among positive G | V lowers margin among positive G | K eliminates positive gain | V eliminates positive gain |", "| --- | ---: | ---: | ---: | ---: | ---: |"]
    for name in ("all","retrieval","update","distractor"):
        g=report["groups"][name]
        lines.append(f"| {name} | {g['positive_G_cases']} | {g['E_positive_in_positive_G']['E_K']} | {g['E_positive_in_positive_G']['E_V']} | {g['positive_gain_eliminated']['restore_k']} | {g['positive_gain_eliminated']['restore_v']} |")
    lines += ["", "Counts use the positive-G cases in that row as denominator, not all cases. Eliminating gain requires M_restored <= M_0.", "",
              "### Matched attention: all heads at the fixed read query", "",
              "| Group | Mean action delta R-0 | Mean old delta R-0 | Mean action delta R-K | Max focus difference R-V |",
              "| --- | ---: | ---: | ---: | ---: |"]
    for name in ("all","retrieval","update","distractor","improved","worsened"):
        g=report["groups"][name]
        members = [c for c in report["cases"] if name == "all" or c["operation"] == name or c["outcome_group"] == name]
        maximum = max(c["v_restoration_focus_max_difference"] for c in members)
        at=g["attention_summary"]
        lines.append(f"| {name} | {at['action_delta']['mean']:+.8f} | {at['old_delta']['mean']:+.8f} | {at['action_k_removed']['mean']:+.8f} | {maximum:.8f} |")
    sanity=report["v_observation_sanity"]
    lines += ["", f"V-restoration sanity across all cases: maximum exported focus-probability difference {sanity['max_focus_probability_difference']:.8f}, maximum entropy difference {sanity['max_entropy_difference']:.8f}, identical top-three entries in all cases: {sanity['top_entries_identical_all_cases']}.",
              "Complete attention rows were not archived; these checks cannot directly compare every unexported probability.", "", "### Exploratory associations", "",
              "| Group | G vs action attention delta | G vs old attention delta | E_K vs action attention removed by K |", "| --- | ---: | ---: | ---: |"]
    for name in ("all","retrieval","update","distractor","improved","worsened"):
        correlations=report["groups"][name]["associations"]
        values=[correlations[key]["pearson"] for key in ("G_vs_action_delta","G_vs_old_delta","E_K_vs_action_k_removed")]
        rendered=["undefined" if v is None else f"{v:+.6f}" for v in values]
        lines.append("| "+name+" | "+" | ".join(rendered)+" |")
    lines += ["", "These are case-level descriptive Pearson correlations, not independent causal tests. G and E share M_R algebraically. Outcome groups are defined after seeing G. Four cases per operation and correlated templates do not establish generalization.", "",
              "## F. Next independent test", "",
              "See the [separate prospective follow-up protocol](../../attention-mechanism-protocol.md). The present cases are diagnostic history and cannot verify a trigger.", "",
              "## Per-case signed effects", "", "| Case | Operation | M_0 | M_R | G | E_K | E_V | E_KV | J |", "| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |"]
    for c in report["cases"]:
        lines.append("| "+c["case_id"]+" | "+c["operation"]+" | "+f"{c['margins']['baseline']:+.6f} | {c['margins']['recirculation']:+.6f} | "+" | ".join(f"{c[key]:+.6f}" for key in ("G","E_K","E_V","E_KV","J"))+" |")
    lines += ["", "Raw margins and all per-head endpoint changes are in the adjacent CSV tables. Undefined correlations remain null with a reason in JSON. Hashes bind the trace, dataset, manifest and frozen selection to the original evaluation.", ""]
    path.write_text("\n".join(lines))


def main():
    p = argparse.ArgumentParser()
    p.add_argument("stage", choices=["select", "report", "mechanism"])
    p.add_argument("trace")
    p.add_argument("output")
    p.add_argument("--selection-file")
    p.add_argument("--reference-report")
    args = p.parse_args()
    if args.stage == "mechanism":
        mechanism_report(args)
        return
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
    result["trace_sha256"] = hashlib.sha256(trace_bytes(args.trace)).hexdigest()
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
