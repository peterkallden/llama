#!/usr/bin/env python3
"""Frozen inspection-end replication; compose existing replay and offline diagnosis.

Prepare and seal before inference. No search, retuning, model loading or promotion
is performed here. Cases, not heads, are resampled as matched scenario triplets.
"""
import argparse
import csv
import hashlib
import importlib.util
import json
import random
import statistics
from pathlib import Path

ROOT = Path(__file__).parent
spec = importlib.util.spec_from_file_location('attention_analysis', ROOT / 'attention-analysis.py')
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)
EPSILON = 0.0001
ARMS = ['baseline','identity','control','recirculation','restore_k','restore_v','restore_both']


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def dataset():
    families = [('compass','whistle','satchel','trunk'),('postcard','stamp','envelope','folder'),
                ('lantern','candle','shelf','alcove'),('hammer','wrench','cabinet','toolbox'),
                ('marble','dice','jar','bucket'),('bracelet','ring','safe','casket'),
                ('notebook','pencil','suitcase','desk'),('shell','pebble','tray','bowl'),
                ('ticket','receipt','wallet','book'),('magnet','clip','bench','rack'),
                ('comb','brush','hamper','bag'),('medal','token','chest','cart')]
    cases = []
    for i,(target,other,old,new) in enumerate(families):
        template = i%3
        language = 'en' if (i//3)%2 == 0 else 'sv'
        before_count,after_count = i%4,i//4
        if language == 'en':
            initial = [f'At the start, the "{target}" rests in the "{old}"',
                       f'The location recorded for the "{target}" is the "{old}"',
                       f'Inventory shows the "{target}" inside the "{old}"'][template]
            other_fact = f'The "{other}" is inside the "{new}".'
            inspect = [f'A clerk checks the "{target}" and leaves it in place.',
                       f'An inspector looks at the "{target}" without relocating it.',
                       f'A worker inspects the "{target}" and does not move it.'][template]
            def move(obj,location):
                return [f'A clerk transfers the "{obj}" to the "{location}".',
                        f'An inspector relocates the "{obj}" into the "{location}".',
                        f'A worker picks up the "{obj}" and places it in the "{location}".'][template]
            question = [f'In which location should someone look for the "{target}"?',
                        f'Name the location containing the "{target}".',
                        f'Which location currently holds the "{target}"?'][template]
            before = ['Rain tapped against a window.','The hallway light flickered briefly.','A distant bell rang twice.'][:before_count]
            after = ['Several minutes passed.','The observer wrote a short note.'][:after_count]
            system = 'Answer with only the quoted location name.'
        else:
            initial = [f'Fr\u00e5n b\u00f6rjan ligger "{target}" i "{old}"',
                       f'Den registrerade platsen f\u00f6r "{target}" \u00e4r "{old}"',
                       f'Inventeringen visar att "{target}" finns i "{old}"'][template]
            other_fact = f'F\u00f6rem\u00e5let "{other}" finns i "{new}".'
            inspect = [f'En kontrollant granskar "{target}" och l\u00e5ter det ligga kvar.',
                       f'En inspekt\u00f6r tittar p\u00e5 "{target}" utan att flytta det.',
                       f'En arbetare inspekterar "{target}" men flyttar det inte.'][template]
            def move(obj,location):
                return [f'En kontrollant flyttar "{obj}" till "{location}".',
                        f'En inspekt\u00f6r placerar om "{obj}" till "{location}".',
                        f'En arbetare tar "{obj}" och l\u00e4gger det i "{location}".'][template]
            question = [f'P\u00e5 vilken plats ska n\u00e5gon leta efter "{target}"?',
                        f'Ange platsen som inneh\u00e5ller "{target}".',
                        f'Vilken plats inneh\u00e5ller just nu "{target}"?'][template]
            before = ['Regn slog mot ett f\u00f6nster.','Lampan i korridoren blinkade till.','En avl\u00e4gsen klocka ringde tv\u00e5 g\u00e5nger.'][:before_count]
            after = ['N\u00e5gra minuter gick.','Observat\u00f6ren skrev en kort anteckning.'][:after_count]
            system = 'Svara endast med platsens citerade namn.'
        for operation,action in [('retrieval',inspect),('update',move(target,new)),('distractor',move(other,old))]:
            cases.append(dict(id=f'replication-{i+1:02d}-{operation}',scenario=f'scenario-{i+1:02d}',family=i,
                template=template,language=language,operation=operation,target=target,other=other,old=old,new=new,
                before_sentences=before_count,after_sentences=after_count,task_type='object_location',system=system,
                user=' '.join([initial+'.',other_fact,*before,'OBSERVATION:',action,*after,question]),
                old_state_text=initial,update_text=action,question_text=question,entity_text='"'+target+'"',
                expected='"'+(new if operation=='update' else old)+'".',incorrect='"'+(old if operation=='update' else new)+'".',control_case='control'))
    cases.append(dict(id='control',task_type='spatial_relation',system='Answer briefly.',user='A is north of B.',update_text='north',expected='North.',incorrect='South.',control_case=cases[0]['id']))
    return cases


def prepare(folder):
    folder = Path(folder)
    folder.mkdir(parents=True,exist_ok=True)
    if any(folder.iterdir()):
        raise ValueError('Refuse to overwrite an existing frozen batch')
    rows = dataset()
    data = folder/'cases.jsonl'
    data.write_text(''.join(json.dumps(r,ensure_ascii=True)+'\n' for r in rows))
    source_selection = ROOT/'results/attention-qwen3/selection.json'
    (folder/'selection.json').write_bytes(source_selection.read_bytes())
    manifest = dict(schema='retrieval-replication.v1',data_file='cases.jsonl',data_sha256=digest(data),
        selection_file='selection.json',selection_sha256=digest(folder/'selection.json'),
        cases=[r['id'] for r in rows[:-1]],scenarios=sorted({r['scenario'] for r in rows[:-1]}),
        model='Qwen3-0.6B-Q8_0.gguf',model_sha256='9465e63a22add5354d9bb4b99e90117043c7124007664907259bd16d043bb031',
        source=7,destination=2,alpha=.03,beta=1,cache_layer=16,anchor='write',read_rule='entity',extra_passes=1,
        backend='CPU',threads=1,flash_attention=False,arms=ARMS,epsilon=EPSILON,
        bootstrap_draws=10000,bootstrap_seed=20261129,bootstrap_unit='whole scenario triplet',interval='percentile 95% two-sided',
        primary_operations=['retrieval'],primary_metrics=['G','E_K'],secondary_metrics=['G_K','J','attention','other operations'],
        clear_majority_minimum=9,primary_support='lower bootstrap bound > epsilon and at least 9/12 positive cases, independently for G and E_K',
        quadrants='strict signs outside epsilon; any near-zero axis reported separately; retain full 3x3 sign grid',
        sources={p.name:digest(p) for p in [Path(__file__),ROOT/'attention-analysis.py',ROOT/'attention-study.h',ROOT/'main.cpp',ROOT/'attention-observer.h',ROOT/'llama-backend.h',ROOT/'experiment.h',ROOT/'runner.h',ROOT/'window.h',ROOT/'transfer-map.h',ROOT/'run-retrieval-replication.sh',ROOT/'retrieval-replication.md']})
    (folder/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    (folder/'manifest.sha256').write_text(digest(folder/'manifest.json')+'\n')
    verify(folder/'manifest.json')


def verify(path):
    path = Path(path)
    m = json.loads(path.read_text())
    if digest(path) != path.with_suffix('.sha256').read_text().strip():
        raise ValueError('Frozen manifest seal mismatch')
    if m['schema']!='retrieval-replication.v1' or m['epsilon']!=EPSILON or m['arms']!=ARMS:
        raise ValueError('Unexpected replication contract')
    for key,file_key in [('data_sha256','data_file'),('selection_sha256','selection_file')]:
        if digest(path.parent/m[file_key]) != m[key]: raise ValueError('Frozen batch input hash mismatch')
    for name,sha in m['sources'].items():
        if digest(ROOT/name) != sha: raise ValueError('Analysis/runtime source changed after sealing')
    rows = [json.loads(line) for line in (path.parent/m['data_file']).read_text().splitlines()]
    items = [r for r in rows if r['task_type']=='object_location']
    if len(items)!=36 or {r['id'] for r in items}!=set(m['cases']) or len(set(m['cases']))!=36:
        raise ValueError('Missing or duplicated frozen case')
    scenarios = {r['scenario'] for r in items}
    if len(scenarios)!=12 or scenarios!=set(m['scenarios']): raise ValueError('Scenario coverage mismatch')
    for scenario in scenarios:
        group = [r for r in items if r['scenario']==scenario]
        if len(group)!=3 or {r['operation'] for r in group}!={'retrieval','update','distractor'}:
            raise ValueError('Incomplete matched triplet')
        for field in ['target','other','old','new','old_state_text','question_text','entity_text','language','template','family','before_sentences','after_sentences']:
            if len({r[field] for r in group})!=1: raise ValueError('Triplet source mismatch')
        masked = [r['user'].replace(r['update_text'],'<ACTION>') for r in group]
        if len(set(masked))!=1: raise ValueError('Triplets differ beyond the operation sentence')
    return m,items


def signs(gain,effect,epsilon=EPSILON):
    sign = lambda v: '+' if v>epsilon else '-' if v < -epsilon else '0'
    gs,ks = sign(gain),sign(effect)
    if '0' in (gs,ks): return 'near_zero_axis',gs+ks
    return {'++':'both_positive','+-':'improved_without_positive_K','-+':'positive_K_without_improvement','--':'neither_positive'}[gs+ks],gs+ks


def bootstrap(cases,draws=10000,seed=20261129):
    blocks = {}
    for c in cases:
        block=blocks.setdefault(c['scenario'],{})
        if c['operation'] in block:raise ValueError('Duplicate operation within a triplet')
        block[c['operation']]=c
    if not blocks or any(set(b)!={'retrieval','update','distractor'} for b in blocks.values()): raise ValueError('Resample complete triplets only')
    keys = sorted(blocks)
    rng = random.Random(seed)
    samples = {(op,key):[] for op in ('retrieval','update','distractor') for key in ('G','E_K','G_K','J')}
    for _ in range(draws):
        chosen = rng.choices(keys,k=len(keys))
        for (op,key),values in samples.items(): values.append(statistics.mean(blocks[b][op][key] for b in chosen))
    result = {}
    for (op,key),values in samples.items():
        values.sort()
        result.setdefault(op,{})[key]=[values[int(draws*.025)],values[int(draws*.975)-1]]
    return result


def report(trace,manifest,output):
    m,items = verify(manifest)
    events = [json.loads(line) for line in a.trace_bytes(trace).splitlines()]
    configs = [e for e in events if e['event']=='configuration']
    if len(configs)!=1 or any(configs[0].get(k)!=v for k,v in dict(experiment_mode='attention-replication',backend='CPU',threads=1,beta=1,extra_passes=1).items()) or abs(configs[0]['alpha']-.03)>1e-8:
        raise ValueError('Replication inference configuration mismatch')
    records = [e for e in events if e['event']=='attention_study']
    if len(records)!=36 or {r['case_id'] for r in records}!=set(m['cases']): raise ValueError('Incomplete or duplicate replication')
    for r in records:
        if (r['source'],r['destination'],r['anchor'])!=(7,2,'write') or r['phase']!='evaluate' or r['flash_attention'] or not all(r[k] for k in ('observation_checked','identity_checked','norm_matched')):
            raise ValueError('Replication correctness gate failed')
    inventory_events = [e for e in events if e['event']=='attention_tokens']
    inventories = {e['case_id']:e for e in inventory_events}
    if len(inventories)!=36 or len(inventory_events)!=36: raise ValueError('Missing or duplicate token inventories')
    cases,heads = a.mechanism_cases(records,{r['id']:r for r in items},inventories,expected_cases=36)
    by_id = {r['id']:r for r in items}
    for c in cases:
        c['scenario'] = by_id[c['case_id']]['scenario']
        c['G_K'] = c['margins']['restore_k']-c['margins']['baseline']
        if abs(c['G_K']-(c['G']-c['E_K']))>1e-9: raise ValueError('K-restored net gain identity failed')
        c['quadrant'],c['sign_cell'] = signs(c['G'],c['E_K'])
    intervals = bootstrap(cases,m['bootstrap_draws'],m['bootstrap_seed'])
    groups = {}
    for op in ('retrieval','update','distractor'):
        group = [c for c in cases if c['operation']==op]
        names = ('both_positive','improved_without_positive_K','positive_K_without_improvement','neither_positive','near_zero_axis')
        groups[op] = dict(n=len(group),quadrants={name:sum(c['quadrant']==name for c in group) for name in names},
            sign_grid={g+k:sum(c['sign_cell']==g+k for c in group) for g in ('+','0','-') for k in ('+','0','-')},
            metrics={key:dict(a.signed_summary([c[key] for c in group]),bootstrap_95=intervals[op][key],positive_outside_epsilon=sum(c[key]>EPSILON for c in group),near_zero=sum(abs(c[key])<=EPSILON for c in group)) for key in ('G','E_K','G_K','E_V','E_KV','J') if key in intervals[op]},
            secondary={key:a.signed_summary([c[key] for c in group]) for key in ('E_V','E_KV')},
            max_v_focus_difference=max(c['v_restoration_focus_max_difference'] for c in group),
            associations={'G_vs_E_K':a.association([c['G'] for c in group],[c['E_K'] for c in group]),
                          'G_vs_G_K':a.association([c['G'] for c in group],[c['G_K'] for c in group])})
    primary = {key:dict(mean=groups['retrieval']['metrics'][key]['mean'],bootstrap_95=intervals['retrieval'][key],
                       positives=groups['retrieval']['metrics'][key]['positive_outside_epsilon'],
                       supported=intervals['retrieval'][key][0]>EPSILON and groups['retrieval']['metrics'][key]['positive_outside_epsilon']>=m['clear_majority_minimum']) for key in ('G','E_K')}
    result = dict(schema='retrieval-replication-report.v1',manifest_sha256=digest(manifest),trace_sha256=hashlib.sha256(a.trace_bytes(trace)).hexdigest(),
                  primary=primary,joint_pattern_supported=all(v['supported'] for v in primary.values()),epsilon=EPSILON,groups=groups,cases=cases,
                  interpretation='A locked replication, not a policy or proof that K alone causes benefit. G and E_K share M_R; correlation is secondary.',
                  heads=len(heads),bootstrap_unit='12 whole matched scenario triplets; never 36 independent cases or 576 independent heads')
    output = Path(output)
    output.write_text(json.dumps(result,indent=2)+'\n')
    rows = [{k:c[k] for k in ('case_id','scenario','operation','language','template','G','E_K','G_K','E_V','E_KV','J','quadrant','sign_cell','specific_gain')} | {'M_'+k:v for k,v in c['margins'].items()} for c in cases]
    for suffix,table in [('cases',rows),('heads',heads)]:
        with output.with_suffix('.'+suffix+'.csv').open('w',newline='') as stream:
            writer=csv.DictWriter(stream,fieldnames=list(table[0]),lineterminator='\n');writer.writeheader();writer.writerows(table)
    text=['# Independent inspection-end retrieval replication','',
          'Frozen Qwen3 0.6B Q8_0, 7 -> 2/write, alpha .03, beta 1, cache layer 16. Twelve new matched triplets.',
          '', '## Primary retrieval results','', '| Measure | Mean | 95% scenario bootstrap | Positive outside epsilon | Locked support rule passed |',
          '| --- | ---: | --- | ---: | --- |']
    for key,v in primary.items(): text.append(f"| {key} | {v['mean']:+.6f} | {v['bootstrap_95']} | {v['positives']}/12 | {v['supported']} |")
    text += ['', 'Support requires lower bound > 0.0001 and at least 9/12 positive cases for each primary measure. Both must pass for joint support.',
             '', '## Operations','', '| Operation | G mean | G median | G positive | E_K mean | G_K mean | J mean |', '| --- | ---: | ---: | ---: | ---: | ---: | ---: |']
    for op,g in groups.items():
        v=g['metrics'];text.append(f"| {op} | {v['G']['mean']:+.6f} | {v['G']['median']:+.6f} | {v['G']['positive_outside_epsilon']}/12 | {v['E_K']['mean']:+.6f} | {v['G_K']['mean']:+.6f} | {v['J']['mean']:+.6f} |")
    text += ['', '## Four strict-sign categories and near-zero cases','', '| Operation | Both positive | Improved without positive K | Positive K without improvement | Neither positive | Near-zero axis |', '| --- | ---: | ---: | ---: | ---: | ---: |']
    for op,g in groups.items():text.append('| '+op+' | '+' | '.join(str(n) for n in g['quadrants'].values())+' |')
    text += ['', 'The same +/-0.0001 band defines all classifications. The JSON retains all nine sign cells and every raw value. Negative G with positive E_K is not a successful intervention.',
             '', 'G_K = M_K - M_0 = G - E_K. Full restoration effects are not normalized or treated as an explained fraction. Attention covers fixed endpoints, not whole semantic spans.',
             '', 'Intervals resample complete scenario triplets. Secondary comparisons are descriptive and unadjusted. Twelve scenarios and related templates limit generalization.',
             '', 'All baseline/identity/norm/observer and matched query/head/mask gates must pass before interpreting the result. No parameter was retuned after evaluation.', '']
    output.with_suffix('.md').write_text('\n'.join(text))


def main():
    p=argparse.ArgumentParser()
    p.add_argument('stage',choices=['prepare','verify','report'])
    p.add_argument('path')
    p.add_argument('--manifest')
    p.add_argument('--output')
    args=p.parse_args()
    if args.stage=='prepare':prepare(args.path)
    elif args.stage=='verify':verify(args.path)
    else:
        if not args.manifest or not args.output:raise ValueError('Report needs --manifest and --output')
        report(args.path,args.manifest,args.output)


if __name__=='__main__':main()
