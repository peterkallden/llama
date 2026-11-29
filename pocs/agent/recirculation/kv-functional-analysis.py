"""Describe local K/V restoration effects without inferring a circuit or trigger."""
import csv
import hashlib
import itertools
import json
from pathlib import Path
import statistics
import sys


def analyze(trace,manifest,cases,split,output):
    manifest=json.loads(Path(manifest).read_text())
    case_path=Path(cases)
    if hashlib.sha256(case_path.read_bytes()).hexdigest()!=manifest['splits'][split]['sha256']:
        raise ValueError('case hash differs from frozen manifest')
    metadata={r['id']:r for r in map(json.loads,case_path.read_text().splitlines()) if r['task_type']=='object_location'}
    expected=set(itertools.product(manifest['splits'][split]['cases'],[tuple(p) for p in manifest['pairs']],manifest['cache_layers']))
    indexed={}
    rows=[r for r in map(json.loads,Path(trace).read_text().splitlines()) if r.get('event')=='kv_functional_trace']
    for row in rows:
        key=(row['case_id'],(row['source'],row['destination']),row['cache_layer'])
        if key in indexed or not row['restored_before_suffix'] or not row['identity_checked']:
            raise ValueError('duplicate or unchecked restoration record')
        if row['first_suffix_position']!=row['position']+1:raise ValueError('invalid restoration timing')
        if len(row['arms'])!=4 or {a['arm'] for a in row['arms']}!={'restore_k','restore_v','restore_both','identity'}:
            raise ValueError('incomplete restoration arms')
        identity=next(a for a in row['arms'] if a['arm']=='identity')
        for branch in ['expected_logprobs','incorrect_logprobs']:
            a=row['full'][branch];b=identity['score'][branch]
            if len(a)!=len(b) or any(abs(x-y)>1e-4 for x,y in zip(a,b)):
                raise ValueError('identity scores differ')
        for arm in row['arms']:
            removed=row['full']['margin']-arm['score']['margin']
            if abs(removed-arm['removed_margin_effect'])>1e-9:raise ValueError('restoration metric mismatch')
            if abs(row['recirculation_gain'])<=manifest['fraction_epsilon'] and arm['removed_fraction'] is not None:
                raise ValueError('near-zero effect ratio must be undefined')
        indexed[key]=row
    if set(indexed)!=expected:raise ValueError('incomplete experiment')
    details=[]
    for row in rows:
        item=metadata[row['case_id']]
        details.append(dict(case_id=row['case_id'],family=item['family'],operation=item['operation'],language=item['language'],
            source=row['source'],destination=row['destination'],cache_layer=row['cache_layer'],gain=row['recirculation_gain'],
            removed={a['arm']:a['removed_margin_effect'] for a in row['arms']},
            removed_fractions={a['arm']:a['removed_fraction'] for a in row['arms']},
            key_change=row['key_change'],value_change=row['value_change']))
    summaries=[]
    for source,destination in manifest['pairs']:
        for operation,layer in itertools.product(['retrieval','update','distractor'],manifest['cache_layers']):
            group=[r for r in details if (r['source'],r['destination'],r['operation'],r['cache_layer'])==(source,destination,operation,layer)]
            summaries.append(dict(source=source,destination=destination,operation=operation,layer=layer,
                mean_gain=statistics.mean(r['gain'] for r in group),median_gain=statistics.median(r['gain'] for r in group),
                regressions=sum(r['gain']<0 for r in group),
                key_relative_changes=[r['key_change']['relative_delta'] for r in group],
                value_relative_changes=[r['value_change']['relative_delta'] for r in group],
                mean_removed={arm:statistics.mean(r['removed'][arm] for r in group) for arm in ['restore_k','restore_v','restore_both','identity']}))
    contrasts=[]
    for family,(source,destination) in itertools.product(sorted({x['family'] for x in metadata.values()}),manifest['pairs']):
        group={r['operation']:r for r in details if r['family']==family and (r['source'],r['destination'])==(source,destination) and r['cache_layer']==manifest['cache_layers'][0]}
        contrasts.append(dict(family=family,source=source,destination=destination,
            update_minus_retrieval=group['update']['gain']-group['retrieval']['gain'],
            distractor_minus_retrieval=group['distractor']['gain']-group['retrieval']['gain']))
    elapsed={}
    for row in rows:elapsed[(row['case_id'],row['source'],row['destination'])]=max(elapsed.get((row['case_id'],row['source'],row['destination']),0),row['elapsed_pair_wall_us'])
    report=dict(schema='kv-functional-report.v1',split=split,records=len(rows),summaries=summaries,per_case=details,paired_operation_contrasts=contrasts,
        pair_wall_us=sum(elapsed.values()),retuning=False)
    output=Path(output);output.mkdir(parents=True,exist_ok=True)
    (output/f'{split}-report.json').write_text(json.dumps(report,indent=2)+'\n')
    with open(output/f'{split}-per-case.csv','w') as file:
        fields=['case_id','family','operation','language','source','destination','cache_layer','gain','restore_k_removed','restore_v_removed','restore_both_removed','identity_removed']
        writer=csv.DictWriter(file,fieldnames=fields,lineterminator='\n');writer.writeheader()
        for row in details:
            item={k:row[k] for k in fields if k in row}
            item.update({arm+'_removed':value for arm,value in row['removed'].items()})
            writer.writerow(item)
    print(json.dumps(dict(split=split,records=len(rows),minutes=sum(elapsed.values())/60e6,operation_contrasts=contrasts),indent=2))


if __name__=='__main__':analyze(*sys.argv[1:])
