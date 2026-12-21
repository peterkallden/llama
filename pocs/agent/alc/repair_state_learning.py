"""Recapture FlyDelta repairs in production DSL; compare fixed and growing sidebands."""
import argparse
import copy
import json
import os
from pathlib import Path
import subprocess
import sys
import numpy as np
from artifacts.captures import read_reference_capture
from artifacts.learning_material import key
from artifacts.predictors import load_predictor, predict, export_model, verify_artifact
from artifacts.provenance import digest, write, snapshot_sources, verify_sources, verify_bindings, snapshot_model_presentation, execution_libraries
from contract_learning import read_jsonl, logits, native, unchanged
from learning.replay import sample
from numerics.growth import grow_compact
from runtime.repair_learning import prepare_repairs, verified_pairs, fit_repairs, training_corrections, retention_cases, positive_target_errors
from train_material import files


def register(args):
    root=args.output; study=args.prior_study
    parent=json.loads((study/'protocol.json').read_text()); result=json.loads((study/'results.json').read_text())
    if digest(study/'protocol.json')!=result['protocol_sha256']:raise ValueError('prior study protocol differs')
    verify_sources(parent['sources'],study/'sources')
    source=Path(parent['training']); training=json.loads((source/'results.json').read_text())
    status=training['history'][-1]['status'];config=status['config'];artifact=training['history'][-1]['artifact'];verify_artifact(artifact)
    manifest=json.loads((args.material/'manifest.json').read_text())
    if manifest['material_sha256']!=digest(args.material/'material.jsonl') or manifest['alc_topology']!='single_shared':raise ValueError('shared material identity differs')
    verify_sources(manifest['sources'],args.material/'sources')
    plan=json.loads(args.plan.read_text());cases,links=prepare_repairs(read_jsonl(args.material/'material.jsonl'),plan)
    old_cases={c['scenario']:c for c in read_jsonl(source/'cases.jsonl')}
    retention=retention_cases(old_cases,plan)
    cases+=retention
    if len(cases)>128 or len({c['scenario'] for c in cases})!=len(cases):raise ValueError('capture cases exceed limits or repeat')
    if args.max_new_dimensions<0 or args.max_parameter_bytes<artifact['parameter_bytes']:raise ValueError('invalid growth budget')
    replay_path=source/'learner/versions'/status['current']/'replay.json';replay=json.loads(replay_path.read_text())
    rng=np.random.default_rng();rng.bit_generator.state=copy.deepcopy(replay['rng_state'])
    retained=sample(replay['observations'],config['replay_sample'],rng)
    root.mkdir(parents=True,exist_ok=False)
    (root/'cases.jsonl').write_text(''.join(json.dumps(c)+'\n' for c in cases));write(root/'replay.json',retained)
    bindings={str(args.plan):digest(args.plan),**files(source/'learner')}
    for folder,names in ((args.material,('manifest.json','material.jsonl')),(source,('protocol.json','results.json','cases.jsonl')),(study,('protocol.json','results.json'))):
        bindings.update({str(folder/name):digest(folder/name) for name in names})
    bindings.update(parent['input_bindings']);bindings.update(snapshot_model_presentation(root));bindings.update(execution_libraries(Path(parent['functional'])))
    bindings.update({str(args.verifier):digest(args.verifier)});bindings.update(execution_libraries(args.verifier))
    write(root/'protocol.json',{'schema':'alc-verified-repair-study.v1','sources':snapshot_sources(root),'input_bindings':bindings,
        **{k:parent[k] for k in ('training','baseline','model','model_sha256','observer','observer_sha256','functional','functional_sha256','execution','response_tokens')},
        'cases_sha256':digest(root/'cases.jsonl'),'verifier_binary':str(args.verifier),'links':links,'retention_cases':retention,
        'binding':config['binding'],'parent_artifact':artifact,'replay_sha256':digest(root/'replay.json'),'penalty':config['penalty'],
        'max_new_dimensions':args.max_new_dimensions,'max_parameter_bytes':args.max_parameter_bytes,
        'capture_parent':json.loads((source/'protocol.json').read_text()),
        'admission':'fresh original baseline violated, conditioned satisfied, control violated; shared DSL parser and FlyDelta semantic oracle; train only',
        'growth':'training correction outside old decoder span only; old axes retained; new encoder columns zero; fixed configured ceiling, no evaluation tuning',
        'limitations':'historical smoke-derived repairs with deliberately wrong baseline instructions; not natural user failures or independent task-quality generalization',
        'learning':'paired corrections relative to each frozen parent plus identical original replay and proximal penalty; all configured variants reported',
        'production_eligible':False})
    write(root/'registration.json',{'protocol_sha256':digest(root/'protocol.json')})
    print('Registered repair recapture:',len(links),'relations;',len(cases),'views;',len(retained),'replay rows',flush=True)


def register_reuse(args):
    source=args.study;parent=json.loads((source/'protocol.json').read_text());result=json.loads((source/'results.json').read_text())
    if result['protocol_sha256']!=digest(source/'protocol.json') or not result.get('training_performed'):
        raise ValueError('completed verified repair study required')
    verify_sources(parent['sources'],source/'sources');verify_bindings(parent['input_bindings'])
    verify_bindings({str(source/'cases.jsonl'):parent['cases_sha256'],str(source/'replay.json'):parent['replay_sha256']})
    if digest(source/'evaluation/native.jsonl')!=result['native_sha256']:raise ValueError('prior measured outputs changed')
    capture=Path(parent.get('reference_capture',source/'capture'))
    reference_receipts=Path(parent.get('reference_receipts',source/'reference-receipts.json'))
    qualification=Path(parent.get('reference_qualification',source/'qualification/report.json'))
    if args.max_parameter_bytes<parent['parent_artifact']['parameter_bytes'] or args.max_new_dimensions<0:raise ValueError('invalid growth budget')
    root=args.output;root.mkdir(parents=True,exist_ok=False)
    (root/'cases.jsonl').write_bytes((source/'cases.jsonl').read_bytes());(root/'replay.json').write_bytes((source/'replay.json').read_bytes())
    bindings=dict(parent['input_bindings'])
    for path in (source/'protocol.json',source/'results.json',source/'cases.jsonl',source/'replay.json',source/'admission.json',
            capture/'observed.jsonl',capture/'disabled.jsonl',capture/'provenance.json',reference_receipts,qualification,source/'evaluation/native.jsonl'):
        bindings[str(path)]=digest(path)
    write(root/'protocol.json',{**parent,'sources':snapshot_sources(root),'input_bindings':bindings,
        'reference_capture':str(capture),'reference_receipts':str(reference_receipts),'reference_qualification':str(qualification),
        'reused_study':str(source),'objective_type':args.objective,'max_parameter_bytes':args.max_parameter_bytes,'max_new_dimensions':args.max_new_dimensions,
        'learning':'absolute verified positive after-state with original replay and proximal prior' if args.objective=='positive_state' else parent['learning'],
        'growth':'training positive-target error outside old decoder span' if args.objective=='positive_state' else parent['growth'],
        'limitations':parent['limitations']+'; follow-up after training-source anchor diagnosis; consumed retention is diagnostic, not new independent confirmation'})
    write(root/'registration.json',{'protocol_sha256':digest(root/'protocol.json')})
    print('Registered cached-capture repair follow-up; objective:',args.objective,flush=True)


def scores(root,p,report,arm='original',name='reference',timeout=None):
    responses={(r['scenario'],r['arm']):r for r in report['responses']}
    specs={}
    for link in p['links']:
        for scenario in link['roles'].values():
            if scenario in specs and key(specs[scenario])!=link['verifier_sha256']:raise ValueError('conflicting source verifier')
            specs[scenario]=link['verifier']
    rows=[{'scenario':s,'verifier':v,'parser_valid':responses[s,arm].get('tool_parse_valid',False),
        'tool_call':responses[s,arm].get('tool_call'),'text':responses[s,arm]['text']} for s,v in specs.items() if (s,arm) in responses]
    input_path=root/(name+'-oracle-input.json');output_path=root/(name+'-oracle-output.json');write(input_path,rows)
    subprocess.run([p['verifier_binary'],str(input_path),str(output_path)],check=True,timeout=timeout)
    verdicts=json.loads(output_path.read_text());result={}
    if {r['scenario'] for r in verdicts}!={r['scenario'] for r in rows}:raise ValueError('oracle coverage differs')
    for verdict in verdicts:
        s=verdict['scenario'];response=responses[s,arm]
        result[s]={'parser_valid':verdict.get('parser_valid',response.get('tool_parse_valid',False)),'oracle_known':verdict['known'],
            'intent_fields_match':verdict['passed'],'stop':response['stop'],'text':response['text'],'oracle':verdict}
    write(root/(name+'-receipts.json'),result)
    return result


def run(root):
    p=json.loads((root/'protocol.json').read_text());unchanged(root,p)
    verify_bindings({str(root/'replay.json'):p['replay_sha256']});(root/'execution-started').mkdir(exist_ok=False)
    e=p['execution'];cases=read_jsonl(root/'cases.jsonl');parent=p['capture_parent']
    capture=Path(p.get('reference_capture',root/'capture'))
    if 'reference_capture' not in p:
        subprocess.run([sys.executable,str(Path(__file__).with_name('run_experiment.py')),p['observer'],p['model'],str(capture),
            '--cases',str(root/'cases.jsonl'),'--capture-only','--chat','--endpoint-only','--gpu-layers',e['gpu_layers'],
            '--cache-type-k',e['cache_type'],'--cache-type-v',e['cache_type'],'--max-prompt-tokens',str(e['max_prompt_tokens']),'--context-size',str(e['context_size'])],check=True)
    cached=logits(capture/'observed.jsonl')
    if cached!=logits(capture/'disabled.jsonl'):raise ValueError('observer changes reference logits')
    reference=read_reference_capture(capture,p['binding']['layer'],p['model_sha256'],fresh=True)
    if 'reference_capture' in p:
        receipts=json.loads(Path(p['reference_receipts']).read_text());receipt_sha=digest(Path(p['reference_receipts']))
        print('Reusing bound original captures and actual oracle receipts; no recollection',flush=True)
    else:
        print('Verifying actual source baseline/conditioned/control responses',flush=True)
        qualification=native(root,root/'qualification',p,parent,reference,cases,cached=cached)
        receipts=scores(root,p,qualification);receipt_sha=digest(root/'reference-receipts.json')
    pairs,rejected=verified_pairs(p['links'],reference,receipts,p['binding'],digest(capture/'observed.jsonl'),receipt_sha)
    write(root/'admission.json',{'pairs':pairs,'rejected':rejected})
    if not pairs:
        unchanged(root,p);write(root/'results.json',{'schema':'alc-verified-repair-results.v1','protocol_sha256':digest(root/'protocol.json'),
            'admitted_pairs':0,'rejected':rejected,'training_performed':False,'production_eligible':False})
        print('No fresh verified repairs; no training or growth',flush=True);return
    parameters=load_predictor(p['parent_artifact']);replay=json.loads((root/'replay.json').read_text())
    objective=p.get('objective_type','contrast_delta')
    fixed,fixed_metrics=fit_repairs(parameters,pairs,replay,p['binding'],p['penalty'],objective)
    growth_errors=positive_target_errors(parameters,pairs) if objective=='positive_state' else training_corrections(pairs)
    expanded,growth=grow_compact(parameters,growth_errors,p['max_new_dimensions'],p['max_parameter_bytes'])
    equivalence=max(float(np.max(np.abs(predict(expanded,r['row']['before'])-predict(parameters,r['row']['before'])))) for r in reference.records.values())
    for r in reference.records.values():np.testing.assert_allclose(predict(expanded,r['row']['before']),predict(parameters,r['row']['before']),rtol=1e-5,atol=1e-5)
    grown,grown_metrics=fit_repairs(expanded,pairs,replay,p['binding'],p['penalty'],objective)
    candidates={'frozen':p['parent_artifact']}
    for name,values in (('fixed',fixed),('grown',grown)):
        folder=root/'versions'/name;folder.mkdir(parents=True);artifact,_=export_model(folder,'parameters',values);candidates[name]=artifact
        write(folder/'manifest.json',{'parent':p['parent_artifact'],'artifact':artifact,'objective':p['learning'],'objective_type':objective,
            'admission_sha256':digest(root/'admission.json'),'representation_changed':name=='grown' and growth['added_dimensions']>0,'production_eligible':False})
    write(root/'candidate-lock.json',candidates)
    base_ids={pair['base_scenario'] for pair in pairs};evaluation=[c for c in cases if c['scenario'] in base_ids or c['split']=='evaluation']
    positive={pair['base_scenario']:np.asarray(pair['target_after'],np.float32) for pair in pairs}
    models={name:load_predictor(a) for name,a in candidates.items()};replacements={}
    for c in evaluation:
        s=c['scenario'];before=np.asarray(reference.records[s]['row']['before'],np.float32)
        replacements[s]={name:before+predict(m,before) for name,m in models.items()}
        replacements[s]['teacher_state']=positive.get(s,reference.records[s]['state'])
    print('Evaluating fixed/grown and exact-state controls; all candidates locked',flush=True)
    arms=['identity','frozen','fixed','grown','teacher_state']
    measured=native(root,root/'evaluation',p,parent,reference,evaluation,replacements,cached={s:cached[s] for s in replacements},arm_names=arms)
    if 'reused_study' in p:
        old=json.loads((Path(p['reused_study'])/'evaluation/report.json').read_text())
        controls={(r['scenario'],r['arm']):r['tokens'] for r in old['responses'] if r['arm'] in ('original','identity','frozen','teacher_state')}
        if any(row['tokens']!=controls[row['scenario'],row['arm']] for row in measured['responses'] if (row['scenario'],row['arm']) in controls):
            raise ValueError('cached repeated control answers differ')
    outcomes={arm:scores(root,p,measured,arm,arm) for arm in ['original',*arms]}
    responses={(r['scenario'],r['arm']):r for r in measured['responses']};retention={}
    for arm in arms:
        cohort=[c['scenario'] for c in p['retention_cases']]
        retention[arm]={'contexts':len(cohort),'tokens_equal_frozen':sum(responses[s,arm]['tokens']==responses[s,'frozen']['tokens'] for s in cohort),
            'tokens_equal_original':sum(responses[s,arm]['tokens']==responses[s,'original']['tokens'] for s in cohort)}
    for a in candidates.values():verify_artifact(a)
    unchanged(root,p);verify_bindings({str(root/'replay.json'):p['replay_sha256']})
    write(root/'results.json',{'schema':'alc-verified-repair-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'admitted_pairs':len(pairs),'rejected':rejected,'fits':{'fixed':fixed_metrics,'grown':grown_metrics},'growth':growth,
        'growth_initial_prediction_max_abs':equivalence,'candidates':candidates,'outcomes':outcomes,'retention':retention,
        'native_sha256':digest(root/'evaluation/native.jsonl'),'identity_replay_exact':True,'disabled_observed_exact':True,
        'original_store_unchanged':True,'training_performed':True,'production_eligible':False})
    print('Verified repair learning and growth pilot complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);commands=parser.add_subparsers(dest='command',required=True)
    reg=commands.add_parser('register')
    for name in ('material','prior_study','plan','verifier','output'):reg.add_argument(name,type=lambda s:Path(s).resolve())
    reg.add_argument('--max-new-dimensions',type=int,default=4);reg.add_argument('--max-parameter-bytes',type=int,required=True)
    reuse=commands.add_parser('register-reuse')
    for name in ('study','output'):reuse.add_argument(name,type=lambda s:Path(s).resolve())
    reuse.add_argument('--objective',choices=('positive_state','contrast_delta'),required=True)
    reuse.add_argument('--max-new-dimensions',type=int,default=4);reuse.add_argument('--max-parameter-bytes',type=int,required=True)
    execute=commands.add_parser('run');execute.add_argument('output',type=lambda s:Path(s).resolve())
    args=parser.parse_args()
    if args.command=='register':register(args)
    elif args.command=='register-reuse':register_reuse(args)
    else:run(args.output)
