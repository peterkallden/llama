"""Frozen-control / no-replay / replay stream experiment on cached references."""
import argparse
import json
from pathlib import Path
import time
import numpy as np
from artifacts.captures import ReferenceCapture
from artifacts.predictors import load_predictor, verify_artifact
from artifacts.provenance import digest, snapshot_sources, verify_bindings, verify_sources, write
from calibration_cases import verify
from evaluation.records import verified_report
from evaluation.representations import evaluate_batches
from representation_evaluation import probe_geometric
from learning.sideband import ContinualSideband
from runtime.reference_learning import observations_from_capture
from runtime.probe_protocol import prepare_probe
from runtime.native_process import run_probes

COHORTS={'old':'train','stream':'calibration','diagnostic':'evaluation'}


def version_artifact(learner):
    state=learner.store.state();folder,manifest,_=learner.store.version(state['current'],state['current_sha256'])
    return {**manifest['artifact'],'path':str(folder/'parameters.npz')}


def bind_inputs(source, parent, config, key, cohort):
    role=COHORTS[cohort];layer=int(key.rsplit('-L',1)[1])
    capture=(source/f"capture-evaluation-{config['tag']}") if role=='evaluation' else Path(parent['reused_captures'][f"{role}-{config['tag']}"]['path'])
    if digest(source/f'{role}-cases.jsonl') != parent['cases'][role]:raise ValueError('registered source cases changed')
    if role!='evaluation':
        expected_capture=parent['reused_captures'][f"{role}-{config['tag']}"]
        if digest(capture/'observed.jsonl')!=expected_capture['observed_sha256'] or digest(capture/'provenance.json')!=expected_capture['provenance_sha256']:
            raise ValueError('registered fitting/stream capture changed')
    binding,observations=observations_from_capture(capture,layer,model_sha256=config['model_sha256'],split=role)
    cases={r['scenario']:r for r in map(json.loads,(source/f'{role}-cases.jsonl').read_text().splitlines())}
    by_id={r['source']['scenario']:r for r in observations}
    if set(cases)!=set(by_id):raise ValueError('capture/case cohort mismatch')
    observations=[by_id[s] for s in cases]
    report=verified_report(source/f'{role}-{key}',parent)
    with (source/f'{role}-{key}/probes.jsonl').open() as stream:
        next(stream);probes={r['scenario']:r for r in map(json.loads,stream)}
    records={}
    for scenario,row in by_id.items():
        if not np.array_equal(probes[scenario]['reference_after'],row['after']):raise ValueError('cached native reference differs from capture')
        if verify(cases[scenario])!=report['reference_tasks'][scenario]['expected_choice']:raise ValueError('case truth changed')
        records[scenario]={'row':{'before':row['before'],'split':role},'state':np.asarray(row['after']),
            'tokens':probes[scenario]['tokens']}
    reference=ReferenceCapture({'architecture':binding['architecture'],'width':binding['width']},records)
    bindings={str(path):digest(path) for path in (capture/'observed.jsonl',capture/'provenance.json',source/f'{role}-cases.jsonl',
        source/f'{role}-{key}/report.json',source/f'{role}-{key}/provenance.json',source/f'{role}-{key}/results.jsonl',source/f'{role}-{key}/probes.jsonl')}
    return {'binding':binding,'observations':observations,'reference':reference,'cases':cases,'report':report,'bindings':bindings}


def run(args):
    root=args.output;root.mkdir(parents=True,exist_ok=False);source=args.measurements
    parent=json.loads((source/'protocol.json').read_text());lock=json.loads((args.learners/'learner-lock.json').read_text())
    sources=snapshot_sources(root);bound={str(path):digest(path) for path in (source/'protocol.json',source/'measurement-lock.json',args.learners/'learner-lock.json')}
    configs=parent['configs'];inputs={};frozen={}
    for key in parent['scopes']:
        config=next(c for c in configs if key.startswith(c['tag']+'-L'));inputs[key]={}
        frozen[key]=lock[f'{key}:r8']['geometry'];verify_artifact(frozen[key])
        for cohort in COHORTS:
            data=bind_inputs(source,parent,config,key,cohort);inputs[key][cohort]=data;bound.update(data['bindings'])
        if len(inputs[key]['old']['observations'])!=16 or len(inputs[key]['stream']['observations'])!=24 or len(inputs[key]['diagnostic']['observations'])!=16:
            raise ValueError('unexpected registered stream/cohort sizes')
        ids=[set(inputs[key][cohort]['cases']) for cohort in COHORTS]
        if any(ids[i]&ids[j] for i,j in ((0,1),(0,2),(1,2))):raise ValueError('cohorts overlap')
    protocol={'schema':'alc-continual-stream-protocol.v1','sources':sources,'configs':configs,'scopes':parent['scopes'],
        'binaries':{'llama-alc-functional':{'path':str(args.binary),'sha256':digest(args.binary)}},'input_bindings':bound,
        'rank':8,'updates':3,'batch_size':8,'replay_capacity':16,'replay_sample':8,'max_versions':4,'seed':113,
        'base_artifacts':frozen,'cohorts':{k:{cohort:list(data['cases']) for cohort,data in groups.items()} for k,groups in inputs.items()},
        'learning_partition':'explicitly repurpose previous calibration24 references as three fitting batches; old16 seed replay; diagnostic16 never ingested',
        'stream_order':'case-file order, three consecutive groups of eight; no sorting by labels/errors or outcome selection',
        'penalties':{'no_replay':.01,'replay':.02,'mean_loss_prior_strength':.01/8,
            'reason':'match penalty/training_count for fresh8 versus fresh8+replay8'},
        'native':'all checkpoint artifacts locked before any native evaluation; one replacement and three reference-forced tokens',
        'controls':'frozen and identity comparisons reproduce cached native rows exactly, every cohort and step',
        'evaluation_role':'reused engineering contexts, not independent generalization evidence; base700 remains unused',
        'reporting':'actual KL and answer quality separately; all stages/methods retained; no acceptance limits or winner selection',
        'bootstrap':{'replicates':1000,'seed':113,'unit':'whole context','interval':90},'production_eligible':False}
    write(root/'protocol.json',protocol);checkpoints={};stores={};start=time.perf_counter()
    for key in protocol['scopes']:
        checkpoints[key]={'frozen':{**frozen[key],'candidate_id':'frozen'}};stores[key]={}
        reference=inputs[key]['old'];stream=inputs[key]['stream']['observations'];original=load_predictor(frozen[key])
        for method,sample_count,penalty in (('no_replay',0,.01),('replay',8,.02)):
            learner=ContinualSideband.create(root/f'{key}-{method}',frozen[key],reference['binding'],reference['observations'],
                replay_capacity=16,replay_sample=sample_count,max_pending=8,max_versions=4,penalty=penalty,seed=113)
            pinned=learner.open_request()
            for name,array in original.items():np.testing.assert_array_equal(pinned.parameters[name],array)
            snapshots=[]
            for step in (1,2,3):
                batch=stream[(step-1)*8:step*8]
                observe_start=time.perf_counter()
                if learner.observe(batch)!=8:raise ValueError('new stream observations were not admitted exactly once')
                observe_seconds=time.perf_counter()-observe_start;update_start=time.perf_counter()
                version=learner.update();update_seconds=time.perf_counter()-update_start;artifact=version_artifact(learner)
                version_manifest=json.loads((learner.store.root/'versions'/version/'manifest.json').read_text())
                if artifact['parameter_bytes']!=frozen[key]['parameter_bytes']:raise ValueError('learner budgets differ')
                checkpoints[key][f'{method}_s{step}']={**artifact,'candidate_id':f'{method}_s{step}'}
                state=learner.open_request()
                for name in ('input_mean','input_scale','target_mean','decoder'):np.testing.assert_array_equal(state.parameters[name],original[name])
                snapshots.append({'step':step,'version':version,'artifact':artifact,'status':learner.status(),
                    'observation_seconds':observe_seconds,'update_seconds':update_seconds,'training':version_manifest['diagnostics']})
            for name,array in original.items():np.testing.assert_array_equal(pinned.parameters[name],array)
            stores[key][method]=snapshots
            print('Locked stream checkpoints',key,method,flush=True)
    write(root/'checkpoint-lock.json',checkpoints);write(root/'learning-history.json',stores)
    artifacts_binding={item['path']:item['sha256'] for group in checkpoints.values() for item in group.values()}
    state_binding={str(root/f'{key}-{method}/STATE.json'):digest(root/f'{key}-{method}/STATE.json') for key in protocol['scopes'] for method in ('no_replay','replay')}
    write(root/'inference-lock.json',{'artifacts':artifacts_binding,'learner_states':state_binding})
    print('All stream learners frozen before downstream evaluation',flush=True)
    reports={};selections={}
    for config in configs:
        for key in protocol['scopes']:
            if not key.startswith(config['tag']+'-L'):continue
            reports[key]={};selections[key]={};layer=int(key.rsplit('-L',1)[1])
            for cohort,role in COHORTS.items():
                data=inputs[key][cohort];folder=root/f'evaluation-{key}-{cohort}';folder.mkdir()
                manifest=prepare_probe(folder,config,layer,data['reference'],data['cases'],checkpoints[key],data['report']['reference_tasks'],scoring_partitions=(role,))
                print('Starting stream downstream',key,cohort,flush=True)
                run_probes(args.binary,folder,manifest,data['report']['reference_tasks'],config['gpu_layers'],config['cache_type'])
                report=verified_report(folder,protocol)
                if report['execution_metadata']!=data['report']['execution_metadata'] or any(r['logit_max_abs']!=0 for r in report['checkpoints']+report['replay_checks']):raise ValueError('reference execution changed')
                lookup={(r['scenario'],r['arm'],r['step']):r for r in data['report']['comparisons']}
                for row in report['comparisons']:
                    if row['arm'] not in ('identity','frozen'):continue
                    old=lookup[row['scenario'],'identity' if row['arm']=='identity' else 'pca_r8',row['step']]
                    if {k:v for k,v in row.items() if k!='arm'}!={k:v for k,v in old.items() if k!='arm'}:raise ValueError('frozen control differs from cached outputs')
                reports[key][cohort]=report;selections[key][cohort]={}
                geometry=probe_geometric(folder/'probes.jsonl',checkpoints[key])
                for step in range(4):
                    selected={'frozen':checkpoints[key]['frozen']}
                    if step:selected.update({f'{method}_s{step}':checkpoints[key][f'{method}_s{step}'] for method in ('no_replay','replay')})
                    batch={'scope':f'{key}:{cohort}:s{step}','data_key':digest(source/f'{role}-cases.jsonl'),'report':report,'artifacts':selected,
                           'geometric':{arm:geometry[arm] for arm in selected}}
                    selections[key][cohort][str(step)]=evaluate_batches([batch],partition=role)
                print('Completed stream downstream and exact frozen check',key,cohort,flush=True)
    verify_bindings(bound);verify_bindings(artifacts_binding);verify_bindings(state_binding);verify_sources(sources)
    if digest(args.binary)!=protocol['binaries']['llama-alc-functional']['sha256']:raise ValueError('native binary changed')
    for config in configs:
        if digest(Path(config['model']))!=config['model_sha256']:raise ValueError('original model changed')
    write(root/'results.json',{'schema':'alc-continual-stream-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'reports':reports,'selections':selections,'checkpoint_artifacts':checkpoints,'learning_history':stores,
        'frozen_controls_identical':True,'elapsed_seconds':time.perf_counter()-start,'production_eligible':False})
    print('Continual stream experiment complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('measurements','learners','binary','output'):parser.add_argument(name,type=Path)
    args=parser.parse_args()
    for name in ('measurements','learners','binary','output'):setattr(args,name,getattr(args,name).resolve())
    run(args)
