"""Summarize locked transfer arms and export small standalone SVG heatmaps."""
import json
from pathlib import Path
import statistics
import sys

out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
summary={}
for source in [14,7,11]:
    rows=[r for r in map(json.loads,open(f'/tmp/causal-transfer-{source}.jsonl')) if r.get('event')=='availability']
    if len(rows)!=2:raise ValueError('incomplete transfer arm')
    summary[str(source)]={'mean_margin_gain':statistics.mean(r['margin_gain'] for r in rows),
        'cases':[{k:v for k,v in r.items() if k not in ['destination','source','update_destination','update_source']} for r in rows]}
for index in range(2):
    norms=[s['cases'][index]['patch_norm'] for s in summary.values()]
    if max(norms)-min(norms)>1e-4:raise ValueError('injection norms differ')
(out/'transfer-summary.json').write_text(json.dumps(summary,indent=2)+'\n')

def chart(name,title,rows):
    svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="{70+45*len(rows)}"><rect width="100%" height="100%" fill="white"/>',f'<text x="10" y="25">{title}</text>']
    for i,(label,values) in enumerate(rows):
        y=45+i*45;svg.append(f'<text x="10" y="{y+25}">{label}</text>')
        for j,v in enumerate(values):
            strength=min(220,int(abs(v)*400));color=f'rgb({255-strength},255,{255-strength})' if v>=0 else f'rgb(255,{255-strength},{255-strength})'
            x=230+j*90;svg.append(f'<rect x="{x}" y="{y}" width="85" height="40" fill="{color}"/><text x="{x+2}" y="{y+25}">{v:.4f}</text>')
    svg.append('</svg>');(out/name).write_text(''.join(svg))
chart('transfer.svg','Transfer: source to destination 2; columns are held-out cases 0,1',[(s,[r['margin_gain'] for r in v['cases']]) for s,v in summary.items()])
rows=[]
for source,v in summary.items():
    for r in v['cases']:
        for branch in ['expected','incorrect']:
            before=r[branch+'_baseline_logprobs'];after=r[branch+'_patched_logprobs']
            if before[0]!=after[0]:raise ValueError('A readout lag-one invariant failed')
            rows.append((f'{source}/{r["id"][-1]}/{branch}',[a-b for a,b in zip(after,before)]))
# One intervention position is used in this transfer probe; rows separate branches.
chart('propagation.svg','Token log-probability changes; columns start at continuation lag 1',rows)
print({s:v['mean_margin_gain'] for s,v in summary.items()})
