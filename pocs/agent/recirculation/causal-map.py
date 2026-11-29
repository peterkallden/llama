"""Lock a sparse localization choice and render its development heatmap."""
import collections
import html
import json
import sys

rows=[json.loads(x) for x in open(sys.argv[1])]
rows=[r for r in rows if r.get('event')=='causal_localization']
if not rows: raise ValueError('empty causal map')
scores=collections.defaultdict(list)
for r in rows: scores[r['layer']].append(r['restoration_gain'])
# Layer 2 cannot be a source for destination 2.
chosen=max((l for l in scores if l>2), key=lambda l: sum(scores[l])/len(scores[l]))
selection={'schema':'causal-localization-selection.v1','source':chosen,'destination':2,
 'alpha':0.03,'selection_rule':'maximum mean restoration across development pairs and positions',
 'mean_restoration':{l:sum(v)/len(v) for l,v in scores.items()},
 'reference_source':7,'random_control_source':11,'holdout_used':False}
with open(sys.argv[2],'w') as f:json.dump(selection,f,indent=2)
cells=collections.defaultdict(list)
for r in rows:cells[(r['layer'],r['position'])].append(r['restoration_gain'])
layers=sorted(scores);positions=sorted({r['position'] for r in rows})
parts=['<svg xmlns="http://www.w3.org/2000/svg" width="900" height="300">','<rect width="100%" height="100%" fill="white"/>','<text x="20" y="25">Development restoration gain: layer x absolute token position</text>']
for i,l in enumerate(layers):
 parts.append(f'<text x="10" y="{85+i*55}">{l}</text>')
 for j,p in enumerate(positions):
  values=cells.get((l,p),[])
  if not values:continue
  v=sum(values)/len(values);strength=min(220,int(abs(v)*300))
  color=f'rgb({255-strength},255,{255-strength})' if v>=0 else f'rgb(255,{255-strength},{255-strength})'
  x=60+j*85;y=50+i*55
  parts.append(f'<rect x="{x}" y="{y}" width="80" height="50" fill="{color}"/><text x="{x+3}" y="{y+28}">{v:.4f}</text>')
for j,p in enumerate(positions):parts.append(f'<text x="{60+j*85}" y="235">{p}</text>')
parts.append('</svg>')
with open(sys.argv[3],'w') as f:f.write(''.join(parts))
print(json.dumps(selection))
