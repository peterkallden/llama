"""Report all preregistered transfer configurations and paired contrasts."""
import csv
import hashlib
import itertools
import json
from pathlib import Path
import statistics
import sys


def analyze(trace_path, manifest_path, cases_path, output):
    manifest=json.loads(Path(manifest_path).read_text())
    if hashlib.sha256(Path(cases_path).read_bytes()).hexdigest()!=manifest['case_sha256']:
        raise ValueError('case hash differs from frozen manifest')
    rows=[r for r in map(json.loads,open(trace_path)) if r.get('event')=='transfer_map']
    expected=set(itertools.product(manifest['cases'],manifest['sources'],manifest['destinations'],manifest['anchors']))
    indexed={}
    for r in rows:
        key=(r['case_id'],r['source'],r['destination'],r['anchor'])
        if r['window_end']-r['position']!=2:raise ValueError('replay horizon differs from fixed four-token contract')
        if key in indexed:raise ValueError('duplicate transfer cell')
        if not r['identity_checked'] or not r['norm_matched']:raise ValueError('unchecked cell')
        indexed[key]=r
    if set(indexed)!=expected:raise ValueError(f'incomplete map: {len(indexed)}/{len(expected)} cells')
    for case,anchor in itertools.product(manifest['cases'],manifest['anchors']):
        baseline=[r['baseline'] for key,r in indexed.items() if key[0]==case and key[3]==anchor]
        for branch in ['expected_logprobs','incorrect_logprobs']:
            reference=baseline[0][branch]
            for candidate in baseline[1:]:
                values=candidate[branch]
                if len(values)!=len(reference) or any(abs(a-b)>1e-4 for a,b in zip(reference,values)):
                    raise ValueError('baseline differs across layer configurations')
    output=Path(output);output.mkdir(parents=True,exist_ok=True)
    details=[]
    for key,r in indexed.items():
        direct=r['direct']['margin']-r['baseline']['margin']
        control=r['control']['margin']-r['baseline']['margin']
        details.append(dict(case_id=key[0],source=key[1],destination=key[2],anchor=key[3],direct_gain=direct,
            control_gain=control,specific_gain=direct-control,relative_patch_norm=r['direct']['relative_patch_norm'],
            observation_change_norm=r['direct']['observation_change_norm'],total_wall_us=r['total_wall_us']))
    grouped=[]
    for source,destination,anchor in itertools.product(manifest['sources'],manifest['destinations'],manifest['anchors']):
        group=[r for r in details if (r['source'],r['destination'],r['anchor'])==(source,destination,anchor)]
        gains=[r['direct_gain'] for r in group]
        grouped.append(dict(source=source,destination=destination,anchor=anchor,mean=statistics.mean(gains),
            median=statistics.median(gains),regressions=sum(x<0 for x in gains),
            mean_specific_gain=statistics.mean(r['specific_gain'] for r in group)))
    contrasts=[]
    gain=lambda case,s,d,t:indexed[(case,s,d,t)]['direct']['margin']-indexed[(case,s,d,t)]['baseline']['margin']
    for case in manifest['cases']:
        for source,anchor in itertools.product(manifest['sources'],manifest['anchors']):
            for a,b in [(4,2),(6,2),(6,4)]:
                contrasts.append(dict(case_id=case,kind='destination',source=source,anchor=anchor,a=a,b=b,value=gain(case,source,a,anchor)-gain(case,source,b,anchor)))
        for source,destination in itertools.product(manifest['sources'],manifest['destinations']):
            contrasts.append(dict(case_id=case,kind='position',source=source,destination=destination,value=gain(case,source,destination,'update_end')-gain(case,source,destination,'answer')))
        for destination,anchor in itertools.product(manifest['destinations'],manifest['anchors']):
            for a,b in [(11,7),(14,7),(14,11)]:
                contrasts.append(dict(case_id=case,kind='source',destination=destination,anchor=anchor,a=a,b=b,value=gain(case,a,destination,anchor)-gain(case,b,destination,anchor)))
    interactions=[]
    for case,source in itertools.product(manifest['cases'],manifest['sources']):
        for a,b in [(4,2),(6,2),(6,4)]:
            value=(gain(case,source,a,'update_end')-gain(case,source,b,'update_end'))-(gain(case,source,a,'answer')-gain(case,source,b,'answer'))
            interactions.append(dict(case_id=case,kind='destination_by_position',source=source,a=a,b=b,value=value))
    for case,anchor in itertools.product(manifest['cases'],manifest['anchors']):
        for sa,sb in [(11,7),(14,7),(14,11)]:
            for da,db in [(4,2),(6,2),(6,4)]:
                value=(gain(case,sa,da,anchor)-gain(case,sa,db,anchor))-(gain(case,sb,da,anchor)-gain(case,sb,db,anchor))
                interactions.append(dict(case_id=case,kind='source_by_destination',anchor=anchor,source_a=sa,source_b=sb,destination_a=da,destination_b=db,value=value))
    for case,destination in itertools.product(manifest['cases'],manifest['destinations']):
        for a,b in [(11,7),(14,7),(14,11)]:
            value=(gain(case,a,destination,'update_end')-gain(case,b,destination,'update_end'))-(gain(case,a,destination,'answer')-gain(case,b,destination,'answer'))
            interactions.append(dict(case_id=case,kind='source_by_position',destination=destination,a=a,b=b,value=value))
    report=dict(schema='transfer-map-report.v1',cells=len(rows),configurations=grouped,per_case=details,paired_contrasts=contrasts,interactions=interactions,
        total_wall_us=sum(r['total_wall_us'] for r in rows),retuning=False)
    (output/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    with open(output/'per-case.csv','w') as file:
        writer=csv.DictWriter(file,fieldnames=details[0].keys());writer.writeheader();writer.writerows(details)
    for anchor in manifest['anchors']:
        parts=['<svg xmlns="http://www.w3.org/2000/svg" width="600" height="300"><rect width="100%" height="100%" fill="white"/>',f'<text x="10" y="25">{anchor}: mean gain / mean specific gain</text>']
        for i,source in enumerate(manifest['sources']):
            parts.append(f'<text x="10" y="{85+60*i}">S{source}</text>')
            for j,destination in enumerate(manifest['destinations']):
                r=next(r for r in grouped if (r['source'],r['destination'],r['anchor'])==(source,destination,anchor))
                v=r['mean'];strength=min(220,int(abs(v)*400));color=f'rgb({255-strength},255,{255-strength})' if v>=0 else f'rgb(255,{255-strength},{255-strength})'
                x=70+170*j;y=50+60*i
                parts.append(f'<rect x="{x}" y="{y}" width="165" height="55" fill="{color}"/><text x="{x+5}" y="{y+30}">{v:.4f} / {r["mean_specific_gain"]:.4f}</text>')
        for j,d in enumerate(manifest['destinations']):parts.append(f'<text x="{70+170*j}" y="260">D{d}</text>')
        parts.append('</svg>');(output/f'{anchor}.svg').write_text(''.join(parts))
    print(json.dumps(grouped,indent=2))


if __name__=='__main__':analyze(*sys.argv[1:])
