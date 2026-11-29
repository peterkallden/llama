#!/usr/bin/env python3
"""Bounded oracle opportunity diagnosis, composing the existing attention PoC.

Oracle maxima and A-label-assisted transfer are diagnostics, not online policies.
Prepare/seal first; never choose on B or clip a negative transferred B effect.
"""
import argparse
import csv
import gzip
import hashlib
import importlib.util
import json
import math
import random
import statistics
from pathlib import Path

ROOT=Path(__file__).parent
spec=importlib.util.spec_from_file_location('attention_analysis',ROOT/'attention-analysis.py')
a=importlib.util.module_from_spec(spec);spec.loader.exec_module(a)
CANDIDATES=[(7,2,'write'),(7,2,'read'),(11,4,'write'),(11,4,'read')]
ARMS=['baseline','identity','control','recirculation']
EPSILON=.0001


def sha(path):return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def dataset(smoke=False):
    if smoke:
        original=[json.loads(s) for s in (ROOT/'data/attention-evaluation.jsonl').read_text().splitlines()][0]
        rows=[]
        for form in ('A','B'):
            row=dict(original,id='oracle-smoke-'+form,scenario='oracle-smoke',unit='oracle-smoke-retrieval',form=form,operation='retrieval',language='en')
            if form=='B':
                question='Which location contains the "glove"?'
                row['user']=row['user'].replace(row['question_text'],question);row['question_text']=question
            rows.append(row)
    else:
        families=[('flute','drum','attic','garage'),('telescope','microscope','observatory','laboratory'),
            ('vase','statue','gallery','foyer'),('cap','helmet','pantry','vestibule'),
            ('apron','towel','laundry','storeroom'),('bottle','cup','kitchen','diningroom'),
            ('violin','guitar','studio','auditorium'),('camera','projector','office','classroom'),
            ('chessboard','checkers','lounge','balcony'),('charger','battery','car','van'),
            ('map','atlas','tent','cabin'),('sock','shoe','porch','cellar'),
            ('brooch','earring','dresser','wardrobe'),('screwdriver','pliers','workshop','shed'),
            ('blanket','cushion','bedroom','nursery'),('tablet','phone','reception','conference room'),
            ('mask','goggles','clinic','infirmary'),('sponge','soap','bathroom','washroom'),
            ('kettle','teapot','canteen','cafeteria'),('shovel','rake','greenhouse','barn'),
            ('domino','pawn','sideboard','cupola'),('hourglass','metronome','tower','chapel'),
            ('ornament','figurine','museum','vault'),('scissors','stapler','archive','annex')]
        rows=[]
        for i,(target,other,old,new) in enumerate(families):
            language='en' if (i//4)%2==0 else 'sv'
            for operation in ('retrieval','update','distractor'):
                for form in ('A','B'):
                    if language=='en':
                        initial=(f'Before the visit, the "{target}" is inside the "{old}"' if form=='A' else f'The records place the "{target}" in the "{old}"')
                        other_fact=(f'The "{other}" is in the "{new}".' if form=='A' else f'The recorded location of the "{other}" is the "{new}".')
                        if operation=='retrieval':
                            action=(f'A custodian checks the "{target}" without moving it.' if form=='A' else f'A custodian inspects the "{target}" and leaves it where it was.')
                        else:
                            obj,location=(target,new) if operation=='update' else (other,old)
                            action=(f'A custodian carries the "{obj}" to the "{location}".' if form=='A' else f'A custodian relocates the "{obj}" into the "{location}".')
                        questions=[f'Where should a person search for the "{target}"?',f'Identify the current location of the "{target}".',f'In which place is the "{target}" now?',f'State the location holding the "{target}".']
                        alternate=[f'Name the place in which the "{target}" can be found.',f'Which place currently contains the "{target}"?',f'Give the location where someone would find the "{target}".',f'Where can someone find the "{target}"?']
                        question=(questions if form=='A' else alternate)[i%4]
                        filler=['A cloud crossed the sky.','Someone heard a bell outside.'] if form=='A' else ['A cloud passed overhead.','A bell was audible outside.']
                        after=['Time passed quietly.','The visitor made a note.'] if form=='A' else ['Some quiet moments elapsed.','The visitor wrote a brief note.']
                        system='Answer with only the quoted location name.'
                    else:
                        initial=(f'F\u00f6re bes\u00f6ket finns "{target}" i "{old}"' if form=='A' else f'Registret placerar "{target}" i "{old}"')
                        other_fact=(f'F\u00f6rem\u00e5let "{other}" finns i "{new}".' if form=='A' else f'Den registrerade platsen f\u00f6r "{other}" \u00e4r "{new}".')
                        if operation=='retrieval':
                            action=(f'En vaktm\u00e4stare kontrollerar "{target}" utan att flytta det.' if form=='A' else f'En vaktm\u00e4stare inspekterar "{target}" och l\u00e5ter det ligga kvar.')
                        else:
                            obj,location=(target,new) if operation=='update' else (other,old)
                            action=(f'En vaktm\u00e4stare b\u00e4r "{obj}" till "{location}".' if form=='A' else f'En vaktm\u00e4stare flyttar "{obj}" till "{location}".')
                        question=(f'Var ska n\u00e5gon s\u00f6ka efter "{target}"?' if form=='A' else f'Ange platsen d\u00e4r man nu hittar "{target}".')
                        filler=['Ett moln passerade p\u00e5 himlen.','N\u00e5gon h\u00f6rde en klocka utanf\u00f6r.'] if form=='A' else ['Ett moln gled f\u00f6rbi.','En klocka h\u00f6rdes utanf\u00f6r.']
                        after=['En stund gick i tystnad.','Bes\u00f6karen gjorde en anteckning.'] if form=='A' else ['N\u00e5gra tysta \u00f6gonblick passerade.','Bes\u00f6karen skrev en kort notering.']
                        system='Svara endast med platsens citerade namn.'
                    scenario=f'oracle-{i+1:02d}'
                    rows.append(dict(id=f'{scenario}-{operation}-{form}',scenario=scenario,unit=f'{scenario}-{operation}',form=form,
                        task_type='object_location',operation=operation,language=language,template=i%4,target=target,other=other,old=old,new=new,
                        system=system,user=' '.join([initial+'.',other_fact,*filler[:i%3],action,*after[:(i//3)%3],question]),
                        update_text=action,old_state_text=initial,question_text=question,entity_text='"'+target+'"',
                        expected='"'+(new if operation=='update' else old)+'".',incorrect='"'+(old if operation=='update' else new)+'".'))
    for row in rows:row['control_case']='control'
    rows.append(dict(id='control',task_type='spatial_relation',system='Answer briefly.',user='A is north of B.',update_text='north',expected='North.',incorrect='South.',control_case=rows[0]['id']))
    return rows


def prepare(folder,smoke=False,minimum_gain=.02):
    folder=Path(folder);folder.mkdir(parents=True,exist_ok=True)
    if any(folder.iterdir()):raise ValueError('Refuse to overwrite a frozen batch')
    if not math.isfinite(minimum_gain) or minimum_gain<=EPSILON:raise ValueError('Reporting threshold must exceed numerical epsilon')
    rows=dataset(smoke)
    data=folder/'cases.jsonl';data.write_text(''.join(json.dumps(r,ensure_ascii=True)+'\n' for r in rows))
    (folder/'selection.json').write_bytes((ROOT/'results/attention-qwen3/selection.json').read_bytes())
    sources=['oracle-opportunity.py','oracle-opportunity.md','run-oracle-opportunity.sh','attention-analysis.py','attention-study.h','attention-observer.h','llama-backend.h','main.cpp','experiment.h','runner.h','window.h','transfer-map.h']
    items=rows[:-1]
    manifest=dict(schema='oracle-opportunity.v1',purpose='mechanical_smoke' if smoke else 'independent_diagnostic',
        data_file='cases.jsonl',data_sha256=sha(data),selection_file='selection.json',selection_sha256=sha(folder/'selection.json'),
        cases=[r['id'] for r in items],scenarios=sorted({r['scenario'] for r in items}),units=sorted({r['unit'] for r in items}),
        candidates=[list(c) for c in CANDIDATES],arms=ARMS,case_budget=160,alpha=.03,beta=1,cache_layer=16,read_rule='entity',extra_passes=1,
        model_sha256='9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031',backend='CPU',threads=1,flash_attention=False,
        epsilon=EPSILON,minimum_gain=minimum_gain,bootstrap_draws=10000,bootstrap_seed=20261129,bootstrap_unit='whole scenario including every operation and both formulations',
        selection='Exact maximum on A only; abstain if maximum <= epsilon; exact ties follow fixed candidate order; B outcomes never affect the choice',
        expected_cells=len(items)*4,expected_scored_arms=len(items)*16,sources={name:sha(ROOT/name) for name in sources})
    (folder/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    (folder/'manifest.sha256').write_text(sha(folder/'manifest.json')+'\n')
    verify(folder/'manifest.json')


def verify(path):
    path=Path(path);m=json.loads(path.read_text())
    if sha(path)!=path.with_suffix('.sha256').read_text().strip():raise ValueError('Manifest seal mismatch')
    if m['purpose'] not in ('mechanical_smoke','independent_diagnostic'):raise ValueError('Unknown batch purpose')
    if any(m.get(k)!=v for k,v in dict(case_budget=160,alpha=.03,beta=1,cache_layer=16,read_rule='entity',extra_passes=1,backend='CPU',threads=1,flash_attention=False,bootstrap_draws=10000,bootstrap_seed=20261129).items()):raise ValueError('Frozen execution contract mismatch')
    if not math.isfinite(m['minimum_gain']) or m['minimum_gain']<=EPSILON:raise ValueError('Invalid reporting threshold')
    if m['schema']!='oracle-opportunity.v1' or m['candidates']!=[list(c) for c in CANDIDATES] or m['arms']!=ARMS or m['epsilon']!=EPSILON:raise ValueError('Oracle contract mismatch')
    for file_key,hash_key in [('data_file','data_sha256'),('selection_file','selection_sha256')]:
        if sha(path.parent/m[file_key])!=m[hash_key]:raise ValueError('Frozen input hash mismatch')
    for name,digest in m['sources'].items():
        if sha(ROOT/name)!=digest:raise ValueError('Frozen source changed')
    choice=json.loads((path.parent/m['selection_file']).read_text())
    if choice['holdout_used'] or choice['read_anchor']!='entity':raise ValueError('Read anchor changed')
    items=[r for r in map(json.loads,(path.parent/m['data_file']).read_text().splitlines()) if r['task_type']=='object_location']
    n=2 if m['purpose']=='mechanical_smoke' else 144
    if m['expected_cells']!=4*n or m['expected_scored_arms']!=16*n:raise ValueError('Unequal declared search budget')
    if len(items)!=n or len({r['id'] for r in items})!=n or {r['id'] for r in items}!=set(m['cases']):raise ValueError('Case coverage mismatch')
    units={r['unit'] for r in items};scenarios={r['scenario'] for r in items}
    if units!=set(m['units']) or scenarios!=set(m['scenarios']):raise ValueError('Pair/scenario coverage mismatch')
    for unit in units:
        pair=[r for r in items if r['unit']==unit]
        if len(pair)!=2 or {r['form'] for r in pair}!={'A','B'}:raise ValueError('Incomplete formulation pair')
        for key in ['scenario','operation','expected','incorrect','language','entity_text']:
            if pair[0][key]!=pair[1][key]:raise ValueError('A/B semantic identity mismatch')
        if m['purpose']!='mechanical_smoke':
            for key in ['target','other','old','new']:
                if pair[0][key]!=pair[1][key]:raise ValueError('A/B fact identity mismatch')
    if m['purpose']!='mechanical_smoke':
        if len(scenarios)!=24:raise ValueError('Expected 24 new scenarios')
        for scenario in scenarios:
            group=[r for r in items if r['scenario']==scenario]
            if len(group)!=6 or {r['operation'] for r in group}!={'retrieval','update','distractor'}:raise ValueError('Incomplete scenario')
            for key in ('target','other','old','new','language','template'):
                if len({r[key] for r in group})!=1:raise ValueError('Scenario fact mismatch')
            for form in ('A','B'):
                same_form=[r for r in group if r['form']==form]
                if len({r['user'].replace(r['update_text'],'<ACTION>') for r in same_form})!=1:raise ValueError('Unmatched operation prompts')
            for r in group:
                answer='"'+(r['new'] if r['operation']=='update' else r['old'])+'".'
                wrong='"'+(r['old'] if r['operation']=='update' else r['new'])+'".'
                if (r['expected'],r['incorrect'])!=(answer,wrong):raise ValueError('Operation label mismatch')
    return m,items


def choose(gains,epsilon=EPSILON):
    if len(gains)!=4 or not all(math.isfinite(g) for g in gains):raise ValueError('Expected four finite candidate gains')
    index=max(range(4),key=gains.__getitem__)
    return index if gains[index]>epsilon else None


def pair_effects(recirc_a,control_a,recirc_b,control_b,epsilon=EPSILON):
    ir,ic=choose(recirc_a,epsilon),choose(control_a,epsilon)
    # Raw maxima retain the exact mathematical ceiling, including tiny positives.
    oracle_r=(max(0.,*recirc_a)+max(0.,*recirc_b))/2
    oracle_c=(max(0.,*control_a)+max(0.,*control_b))/2
    transfer_r=0. if ir is None else recirc_b[ir]
    transfer_c=0. if ic is None else control_b[ic]
    return dict(oracle_R=oracle_r,oracle_control=oracle_c,oracle_gap=oracle_r-oracle_c,
        oracle_R_A=max(0.,*recirc_a),oracle_R_B=max(0.,*recirc_b),
        oracle_control_A=max(0.,*control_a),oracle_control_B=max(0.,*control_b),
        transfer_R=transfer_r,transfer_control=transfer_c,transfer_gap=transfer_r-transfer_c,
        choice_R_A=ir,choice_control_A=ic,choice_R_B=choose(recirc_b,epsilon),
        selected_R_A=ir is not None,selected_control_A=ic is not None,
        fixed_R=[(x+y)/2 for x,y in zip(recirc_a,recirc_b)],fixed_control=[(x+y)/2 for x,y in zip(control_a,control_b)])


def trace_events(path):
    opener=gzip.open if str(path).endswith('.gz') else open
    with opener(path,'rb') as stream:
        while True:
            line=stream.readline(16*1024*1024+1)
            if not line:break
            if len(line)>16*1024*1024:raise ValueError('Trace event exceeds bounded row budget')
            yield json.loads(line),line


def decode_cells(events,items,inventories=None):
    metadata={r['id']:r for r in items}
    records=(e for e in events if e['event']=='attention_study')
    values={case:{} for case in metadata};baseline_max=identity_max=norm_max=0.
    if inventories is None:inventories={e['case_id']:e for e in events if e['event']=='attention_tokens'}
    if set(inventories)!=set(metadata):raise ValueError('Missing/unexpected token inventory')
    reference={}
    for cell in records:
        case=cell['case_id'];key=(cell['source'],cell['destination'],cell['anchor'])
        if case not in values or key not in CANDIDATES or key in values[case]:raise ValueError('Unexpected/duplicate candidate')
        if cell['phase']!='evaluate' or cell['flash_attention'] or not all(cell[k] for k in ('observation_checked','identity_checked','norm_matched')):raise ValueError('Replay correctness gate failed')
        spec=metadata[case];inv=inventories[case]
        old=a.span_tokens(inv,spec['old_state_text'])[-1];write=a.span_tokens(inv,spec['update_text'])[-1]
        read=a.span_tokens(inv,spec['entity_text'],within=spec['question_text'])[-1]
        if (cell['old_position'],cell['write_position'],cell['read_position'],cell['entity_position'])!=(old,write,read,read) or cell['position']!=(write if key[2]=='write' else read):raise ValueError('Input anchor mismatch')
        arms={v['arm']:v for v in cell['arms']}
        if len(cell['arms'])!=4 or set(arms)!=set(ARMS):raise ValueError('Unequal treatment/control search budget')
        for arm in arms.values():
            a.validate_observations(arm)
            if not all(math.isfinite(v) for v in [arm['margin'],*arm['expected_logprobs'],*arm['incorrect_logprobs']]) or abs(sum(arm['expected_logprobs'])-sum(arm['incorrect_logprobs'])-arm['margin'])>1e-9:raise ValueError('Invalid margin')
            query=[row for row in arm['attention'] if row.get('pass','A')=='A' and row['query_position']==read]
            if len(query)!=1 or query[0]['layer']!=16:raise ValueError('Missing matched entity read')
            if any(not {old,write} <= {e['position'] for e in h['entries']} for h in query[0]['heads']):raise ValueError('Missing attention endpoints')
        if case not in reference:reference[case]={k:v for k,v in arms['baseline'].items() if k!='attention'}
        base=reference[case]
        for branch in ('expected_logprobs','incorrect_logprobs'):
            for name in ARMS:
                if len(arms[name][branch])!=len(base[branch]):raise ValueError('Continuation mismatch')
            baseline_max=max(baseline_max,max(abs(x-y) for x,y in zip(base[branch],arms['baseline'][branch])))
            identity_max=max(identity_max,max(abs(x-y) for x,y in zip(base[branch],arms['identity'][branch])))
        if abs(base['margin']-arms['baseline']['margin'])>EPSILON or abs(base['margin']-arms['identity']['margin'])>EPSILON:raise ValueError('No common baseline')
        if not all(math.isfinite(arms[name]['patch_norm']) and arms[name]['patch_norm']>=0 for name in ('control','recirculation')):raise ValueError('Invalid patch norm')
        norm_max=max(norm_max,abs(arms['control']['patch_norm']-arms['recirculation']['patch_norm']))
        if baseline_max>EPSILON or identity_max>EPSILON or norm_max>EPSILON:raise ValueError('Identity/baseline/norm mismatch')
        values[case][key]=dict(arms={name:{k:v for k,v in arm.items() if k!='attention'} for name,arm in arms.items()},base=base['margin'],wall_us=cell['wall_us'])
    if sum(len(v) for v in values.values())!=4*len(items):raise ValueError('Incomplete candidate grid')
    return values,dict(max_baseline_token_difference=baseline_max,max_identity_token_difference=identity_max,max_patch_norm_difference=norm_max)


def group_statistics(rows,draws,seed,minimum_gain):
    metrics=['oracle_R','oracle_control','oracle_gap','transfer_R','transfer_control','transfer_gap']
    metrics += [f'fixed_R_{i}' for i in range(4)]+[f'fixed_control_{i}' for i in range(4)]
    scenarios=sorted({r['scenario'] for r in rows});rng=random.Random(seed)
    resamples=[rng.choices(range(len(scenarios)),k=len(scenarios)) for _ in range(draws)]
    result={}
    for operation in ['all',*sorted({r['operation'] for r in rows})]:
        group=[r for r in rows if operation=='all' or r['operation']==operation]
        clusters={s:[r for r in group if r['scenario']==s] for s in scenarios}
        if any(not v for v in clusters.values()):raise ValueError('Unbalanced operation/scenario coverage')
        stats={}
        for metric in metrics:
            get=lambda row:row[metric] if metric in row else row['fixed_R' if metric.startswith('fixed_R_') else 'fixed_control'][int(metric.rsplit('_',1)[1])]
            values=[get(r) for r in group]
            block_means=[statistics.mean(get(r) for r in clusters[s]) for s in scenarios]
            samples=sorted(sum(block_means[i] for i in draw)/len(draw) for draw in resamples)
            stats[metric]=dict(n_pairs=len(values),mean=statistics.mean(values),median=statistics.median(values),
                bootstrap_95=[samples[int(draws*.025)],samples[int(draws*.975)-1]],
                positive=sum(v>EPSILON for v in values),negative=sum(v < -EPSILON for v in values),near_zero=sum(abs(v)<=EPSILON for v in values),
                above_reporting_threshold=sum(v>=minimum_gain for v in values))
        result[operation]=dict(scenarios=len(scenarios),pairs=len(group),metrics=stats,
            selected_R_A=sum(r['selected_R_A'] for r in group),selected_control_A=sum(r['selected_control_A'] for r in group),
            selected_R_B_negative=sum(r['selected_R_A'] and r['transfer_R'] < -EPSILON for r in group))
    return result


def report(trace,manifest,output):
    m,items=verify(manifest)
    configs=[];inventories={};trace_hash=hashlib.sha256();event_count=0
    for event,raw in trace_events(trace):
        trace_hash.update(raw);event_count+=1
        if event_count>1+5*len(items):raise ValueError('Unexpected trace event count')
        if event['event']=='configuration':configs.append(event)
        elif event['event']=='attention_tokens':
            if event['case_id'] in inventories:raise ValueError('Duplicate token inventory')
            inventories[event['case_id']]=event
        elif event['event']!='attention_study':raise ValueError('Unknown trace event')
    if event_count!=1+5*len(items):raise ValueError('Incomplete trace')
    if len(configs)!=1 or any(configs[0].get(k)!=v for k,v in dict(experiment_mode='oracle-opportunity',backend='CPU',threads=1,beta=1,extra_passes=1).items()) or abs(configs[0]['alpha']-.03)>1e-8:raise ValueError('Inference profile mismatch')
    values,gates=decode_cells((event for event,_ in trace_events(trace)),items,inventories);by_unit={r['unit']:{f:next(x for x in items if x['unit']==r['unit'] and x['form']==f) for f in ('A','B')} for r in items}
    pairs=[];case_rows=[]
    for unit,forms in sorted(by_unit.items()):
        vectors={}
        for form,item in forms.items():
            cells=values[item['id']];baseline=cells[CANDIDATES[0]]['base']
            vectors[form]={name:[cells[c]['arms'][name]['margin']-baseline for c in CANDIDATES] for name in ('recirculation','control')}
            for i,candidate in enumerate(CANDIDATES):
                arms=cells[candidate]['arms']
                case_rows.append(dict(case_id=item['id'],unit=unit,scenario=item['scenario'],operation=item['operation'],form=form,candidate=i,
                    source=candidate[0],destination=candidate[1],anchor=candidate[2],M_0=baseline,M_R=arms['recirculation']['margin'],M_control=arms['control']['margin'],
                    G=vectors[form]['recirculation'][i],G_control=vectors[form]['control'][i],wall_us=cells[candidate]['wall_us']))
        pairs.append(dict(unit=unit,scenario=forms['A']['scenario'],operation=forms['A']['operation'],**pair_effects(vectors['A']['recirculation'],vectors['A']['control'],vectors['B']['recirculation'],vectors['B']['control'])))
    groups=group_statistics(pairs,m['bootstrap_draws'],m['bootstrap_seed'],m['minimum_gain'])
    result=dict(schema='oracle-opportunity-report.v1',purpose=m['purpose'],manifest_sha256=sha(manifest),trace_sha256=trace_hash.hexdigest(),candidates=m['candidates'],gates=gates,
        groups=groups,pairs=pairs,cases=case_rows,interpretation='In-sample label-based opportunity and A-label-assisted transfer, not a deployable predictor or generalization proof.',
        cost=dict(cells=len(case_rows),scored_arms=4*len(case_rows),summed_cell_wall_seconds=sum(r['wall_us'] for r in case_rows)/1e6))
    output=Path(output);output.write_text(json.dumps(result,indent=2)+'\n')
    for suffix,table in [('cases',case_rows),('pairs',[{k:v for k,v in row.items() if not isinstance(v,list)} for row in pairs])]:
        with output.with_suffix('.'+suffix+'.csv').open('w',newline='') as stream:
            writer=csv.DictWriter(stream,fieldnames=list(table[0]),lineterminator='\n');writer.writeheader();writer.writerows(table)
    text=['# Oracle opportunity diagnosis','',f"Purpose: {m['purpose']}. {len(items)} formulations, {len(pairs)} pairs, {len(m['scenarios'])} scenarios; four candidates.",'',
          'Candidate indices: 0 = 7 -> 2/write; 1 = 7 -> 2/read; 2 = 11 -> 4/write; 3 = 11 -> 4/read. The raw oracle uses answer labels and maximization with abstention. A positive ceiling alone is not evidence of useful information transfer. A-to-B choice uses A labels only; negative B effects are retained.',
          '', '| Group | Metric | Mean | Median | Scenario bootstrap 95% | Positive / negative / near-zero |','| --- | --- | ---: | ---: | --- | --- |']
    for op,g in groups.items():
        for key,v in g['metrics'].items():text.append(f"| {op} | {key} | {v['mean']:+.6f} | {v['median']:+.6f} | {v['bootstrap_95']} | {v['positive']} / {v['negative']} / {v['near_zero']} |")
    text += ['', 'Both oracles search the same four matched intervention budgets. Fixed candidates are listed individually, not selected as a generalizing winner.',
             'All intervals resample whole scenarios, preserving operations and both formulations. They are exploratory pointwise intervals without multiplicity correction.',
             'All pairs, including A-abstentions and negative transfer outcomes, are retained. Conditional selection counts are in JSON. Internal Pass B attention is not pooled with A.',
             'The result only bounds opportunity for these four interventions, these synthetic state-tracking tasks and this forced-choice margin metric. It is not a global ceiling on Recirculation or free-generation quality.', '']
    output.with_suffix('.md').write_text('\n'.join(text))


def main():
    p=argparse.ArgumentParser();p.add_argument('stage',choices=['prepare','verify','report']);p.add_argument('path')
    p.add_argument('--smoke',action='store_true');p.add_argument('--minimum-gain',type=float,default=.02);p.add_argument('--manifest');p.add_argument('--output')
    args=p.parse_args()
    if args.stage=='prepare':prepare(args.path,args.smoke,args.minimum_gain)
    elif args.stage=='verify':verify(args.path)
    else:
        if not args.manifest or not args.output:raise ValueError('Report requires --manifest and --output')
        report(args.path,args.manifest,args.output)


if __name__=='__main__':main()
