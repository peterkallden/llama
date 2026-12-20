"""Warm positive-state regression at frozen capacity, with typed provenance and replay."""
import argparse
import copy
import json
from pathlib import Path
import time
import numpy as np
from artifacts.captures import read_reference_capture
from artifacts.predictors import load_predictor,export_model,predict,verify_artifact
from artifacts.provenance import digest,write,snapshot_sources,verify_sources,verify_bindings,snapshot_model_presentation,execution_libraries
from contract_learning import read_jsonl,logits,native,unchanged
from evaluation.contract_learning import summarize_candidates
from learning.positive_state import fit_positive_states
from learning.contrast_state import fit_contrast_states
from learning.replay import sample
from runtime.positive_contract import CONDITIONS
from train_material import files


def register(args):
    objective=args.objective
    study=args.study;parent=json.loads((study/'protocol.json').read_text());result=json.loads((study/'results.json').read_text())
    if result['protocol_sha256']!=digest(study/'protocol.json'):raise ValueError('positive study identity differs')
    verify_sources(parent['sources'],study/'sources')
    verify_bindings({str(study/name):sha for name,sha in result['outputs'].items()})
    source=Path(parent['training']);training=json.loads((source/'results.json').read_text());tp=json.loads((source/'protocol.json').read_text())
    artifact=training['history'][-1]['artifact'];verify_artifact(artifact);status=training['history'][-1]['status'];config=status['config']
    replay_path=source/'learner/versions'/status['current']/'replay.json';replay=json.loads(replay_path.read_text())
    rng=np.random.default_rng();rng.bit_generator.state=copy.deepcopy(replay['rng_state'])
    retained=sample(replay['observations'],config['replay_sample'],rng)
    pairs=read_jsonl(study/'paired-state-candidates.jsonl');train_ids={c['scenario'] for c in parent['base_cases'] if c['split']=='train'}
    verdicts={c['scenario']:c['observations'] for c in result['report']['cases']};groups={};skipped={}
    views={(v['base_scenario'],v['condition']):v['scenario'] for v in parent['variant_cases']}
    base=read_reference_capture(source/'capture',config['binding']['layer'],parent['model_sha256'],fresh=True)
    target=read_reference_capture(study/'capture',config['binding']['layer'],parent['model_sha256'],fresh=True)
    for condition in CONDITIONS:
        rows=[copy.deepcopy(r) for r in pairs if r['condition']==condition]
        if {r['base_scenario'] for r in rows}!=train_ids or len(rows)!=len(train_ids):raise ValueError('positive training pair coverage differs')
        for r in rows:
            if (r['view_scenario']!=views[r['base_scenario'],condition] or r['base_capture_sha256']!=digest(source/'capture/observed.jsonl') or r['target_capture_sha256']!=digest(study/'capture/observed.jsonl') or
                    r['base_before']!=base.records[r['base_scenario']]['row']['before'] or r['base_after']!=base.records[r['base_scenario']]['state'].tolist() or r['target_after']!=target.records[r['view_scenario']]['state'].tolist()):
                raise ValueError('positive state values differ from captured sources')
            r['partition']='train'
        if any(not verdicts[s][kind+condition]['intent_fields_match'] or verdicts[s][kind+condition]['stop']!='eog' for s in train_ids for kind in ('prompt_','state_')):
            skipped[condition]='training-source reference/causal control did not verify requested behavior';continue
        if objective=='contrast_delta':
            for row in rows:row['kind']='cross_context_state_contrast'
        groups[condition]=rows
    if not groups:raise ValueError('no verified training target sets')
    root=args.output;root.mkdir(parents=True,exist_ok=False)
    (root/'cases.jsonl').write_text(''.join(json.dumps(c)+'\n' for c in parent['base_cases']))
    write(root/'targets.json',groups);write(root/'replay.json',retained)
    bindings={str(study/name):digest(study/name) for name in ('protocol.json','results.json','paired-state-candidates.jsonl','capture/observed.jsonl','capture/provenance.json')}
    bindings.update({str(source/name):digest(source/name) for name in ('protocol.json','results.json','capture/observed.jsonl','capture/provenance.json')})
    bindings.update(parent['input_bindings']);bindings.update(files(source/'learner'))
    bindings.update({str(study/name):sha for name,sha in result['outputs'].items()})
    bindings.update({artifact['path']:artifact['sha256'],str(replay_path):digest(replay_path)})
    bindings.update(snapshot_model_presentation(root));bindings.update(execution_libraries(Path(parent['functional'])))
    write(root/'protocol.json',{'schema':'alc-positive-state-learning.v1','objective_type':objective,'sources':snapshot_sources(root),'input_bindings':bindings,
        **{k:parent[k] for k in ('training','baseline','model','model_sha256','observer','observer_sha256','functional','functional_sha256','execution','response_tokens','base_cases','expectations')},
        'cases_sha256':digest(root/'cases.jsonl'),'target_sha256':digest(root/'targets.json'),'replay_sha256':digest(root/'replay.json'),
        'parent_artifact':artifact,'binding':config['binding'],'penalty':config['penalty'],'conditions':list(groups),'skipped':skipped,
        'replay_sample':len(retained),'parameter_bytes':artifact['parameter_bytes'],
        'objective':('conditioned minus control state as a correction to frozen parent prediction' if objective=='contrast_delta' else 'positive conditioned after-state minus (base input + predicted residual)')+', historical original-state replay and proximal parameter prior',
        'selection':'training-source eligibility only; all eligible conditions fitted once; no held-out selection/tuning',
        'limitations':'consumed historical diagnostic cases; not independently novel generalization; not a token-level loss or JEPA proof; contrast controls are not verified negative examples',
        'publication':'immutable experiment candidate versions; does not alter the original-reference continual store or production inference',
        'production_eligible':False})
    write(root/'registration.json',{'protocol_sha256':digest(root/'protocol.json')})
    print('Registered positive state learners',list(groups),'with',len(retained),'shared replay references',flush=True)


def run(root):
    p=json.loads((root/'protocol.json').read_text());unchanged(root,p)
    verify_bindings({str(root/'targets.json'):p['target_sha256'],str(root/'replay.json'):p['replay_sha256']})
    (root/'execution-started').mkdir(exist_ok=False)
    parameters=load_predictor(p['parent_artifact']);frozen={k:v.copy() for k,v in parameters.items()}
    targets=json.loads((root/'targets.json').read_text());replay=json.loads((root/'replay.json').read_text());candidates={'frozen':p['parent_artifact']};fits={}
    fit=fit_contrast_states if p.get('objective_type')=='contrast_delta' else fit_positive_states
    for condition in p['conditions']:
        start=time.perf_counter();updated,metrics=fit(parameters,targets[condition],replay,p['binding'],p['penalty'])
        folder=root/'versions'/condition;folder.mkdir(parents=True)
        artifact,_=export_model(folder,'parameters',updated)
        if artifact['parameter_bytes']!=p['parameter_bytes']:raise ValueError('candidate budget differs')
        candidates[condition]=artifact;fits[condition]={**metrics,'elapsed_seconds':time.perf_counter()-start}
        write(folder/'manifest.json',{'schema':'alc-positive-state-candidate.v1','parent_sha256':p['parent_artifact']['sha256'],
            'objective':p['objective'],'condition':condition,'targets_sha256':p['target_sha256'],'artifact':artifact,'production_eligible':False})
        for name in frozen:np.testing.assert_array_equal(parameters[name],frozen[name])
    write(root/'candidate-lock.json',candidates)
    source=Path(p['training']);parent=json.loads((source/'protocol.json').read_text());reference=read_reference_capture(source/'capture',p['binding']['layer'],p['model_sha256'],fresh=True)
    models={name:load_predictor(item) for name,item in candidates.items()};replacements={}
    for case in p['base_cases']:
        s=case['scenario'];before=np.asarray(reference.records[s]['row']['before'],dtype=np.float32)
        replacements[s]={name:(before+predict(model,before)).astype(np.float32) for name,model in models.items()}
    arms=['identity',*candidates]
    print('Evaluating locked learned candidates in ordinary prefixes; no extra contract text',flush=True)
    report=native(root,root/'evaluation',p,parent,reference,p['base_cases'],replacements,
        cached={s:v for s,v in logits(source/'capture/observed.jsonl').items() if s in replacements},arm_names=arms)
    previous=json.loads((Path(p['baseline'])/'results.json').read_text())['report']
    old={(r['scenario'],r['arm']):r for r in previous['responses']}
    for row in report['responses']:
        if row['arm']=='frozen' and row['tokens']!=old[row['scenario'],'after']['tokens']:raise ValueError('frozen candidate answer differs from cached v19')
    old_rows={(r['scenario'],r['step']):r for r in previous['comparisons'] if r['arm']=='after'}
    for row in report['comparisons']:
        if row['arm']=='frozen' and {k:v for k,v in row.items() if k!='arm'}!={k:v for k,v in old_rows[row['scenario'],0].items() if k!='arm'}:
            raise ValueError('frozen candidate logits differ from cached v19')
    for item in candidates.values():verify_artifact(item)
    unchanged(root,p);verify_bindings({str(root/'targets.json'):p['target_sha256'],str(root/'replay.json'):p['replay_sha256']})
    write(root/'results.json',{'schema':'alc-positive-state-learning-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'candidates':candidates,'fits':fits,'report':summarize_candidates(p['base_cases'],report,p['expectations'],list(candidates)),
        'native_sha256':digest(root/'evaluation/native.jsonl'),'frozen_v19_control_exact':True,'identity_replay_exact':True,
        'original_store_unchanged':True,'production_eligible':False})
    print('Positive state learning and measured comparison complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);commands=parser.add_subparsers(dest='command',required=True)
    register_parser=commands.add_parser('register')
    for name in ('study','output'):register_parser.add_argument(name,type=lambda s:Path(s).resolve())
    register_parser.add_argument('--objective',choices=('positive_state','contrast_delta'),default='positive_state')
    run_parser=commands.add_parser('run');run_parser.add_argument('output',type=lambda s:Path(s).resolve())
    args=parser.parse_args()
    if args.command=='register':register(args)
    else:run(args.output)
