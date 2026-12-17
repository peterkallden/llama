"""Measure frozen scalar-context predictors downstream using cached references."""
import argparse
import json
from pathlib import Path
import shutil
import time
from calibration_cases import verify
from artifacts.provenance import write
from artifacts.captures import read_reference_capture
from artifacts.provenance import snapshot_sources, verify_bindings, verify_sources
from runtime.probe_protocol import prepare_probe
from artifacts.provenance import digest
from evaluation.answers import endpoint_choices
from runtime.native_process import run_probes
from evaluation.records import verified_report
from evaluation.representations import evaluate_batches
from representation_evaluation import transfer_batches
from artifacts.predictors import verify_artifact


def run(args):
    root=args.output;root.mkdir(parents=True,exist_ok=False)
    source=args.measurements;offline=args.learners
    parent=json.loads((source/'protocol.json').read_text());off=json.loads((offline/'results.json').read_text())
    if off['protocol_sha256']!=digest(offline/'protocol.json'):raise ValueError('offline learner protocol changed')
    frozen=json.loads((offline/'learner-lock.json').read_text())
    if off['learners']!=frozen:raise ValueError('offline learner lock differs from results')
    for path,sha in json.loads((offline/'input-bindings.json').read_text()).items():
        if digest(Path(path))!=sha:raise ValueError('offline observation binding changed')
    bindings={str(path):digest(path) for path in (source/'protocol.json',source/'results.json',source/'measurement-lock.json',
        offline/'protocol.json',offline/'results.json',offline/'learner-lock.json',offline/'input-bindings.json')}
    candidates={}
    for key in parent['scopes']:
        candidates[key]={}
        for budget in ('full','r4','r8'):
            items=frozen[f'{key}:{budget}']
            if len({v['parameter_bytes'] for v in items.values()})!=1:raise ValueError('unequal budget')
            for method,item in items.items():
                verify_artifact(item);arm=f'{method}_{budget}'
                identifier=('full_ridge' if budget=='full' else f'pca_{budget}') if method=='geometry' else arm
                candidates[key][arm]={**item,'candidate_id':identifier}
    cases=source/'evaluation-cases.jsonl';shutil.copyfile(cases,root/cases.name)
    captures={}
    for config in parent['configs']:
        cap=source/f"capture-evaluation-{config['tag']}"
        captures[config['tag']]={'path':str(cap.resolve()),'observed_sha256':digest(cap/'observed.jsonl'),'provenance_sha256':digest(cap/'provenance.json')}
    protocol={'schema':'alc-context-downstream-protocol.v1','sources':snapshot_sources(root),'binaries':parent['binaries'],
        'configs':parent['configs'],'scopes':parent['scopes'],'candidates':candidates,'cases':{'evaluation':digest(root/cases.name)},
        'parent_bindings':bindings,'reused_captures':captures,'horizon':3,'profiling':False,
        'inference':'single boundary replacement followed by original-model FFNs under original-reference-forced tokens',
        'evaluation_role':'measured confirmation on existing base800 contexts; not a new independent generalization test',
        'no_training':'all saved offline predictors frozen; no fitting or sensitivity remeasurement',
        'controls':'all geometric comparison rows at all four steps must reproduce prior native records exactly',
        'selection':'actual endpoint/continuation mean KL and FP32 bytes; no acceptance policy supplied, frontier only',
        'production_eligible':False}
    write(root/'protocol.json',protocol);reports={};start=time.perf_counter()
    designs=json.loads((source/'measurement-lock.json').read_text())
    cases={r['scenario']:r for r in map(json.loads,(root/'evaluation-cases.jsonl').read_text().splitlines())}
    for config in protocol['configs']:
        cap=Path(captures[config['tag']]['path']);endpoints=endpoint_choices(cap/'observed.jsonl',cases,verify)
        for key in protocol['scopes']:
            if not key.startswith(config['tag']+'-L'):continue
            layer=int(key.rsplit('-L',1)[1]);reference=read_reference_capture(cap,layer,config['model_sha256']);manifest,records=reference.manifest,reference.records
            if {k:manifest[k] for k in designs[key]['balanced']['execution']}!=designs[key]['balanced']['execution']:raise ValueError('execution mismatch')
            folder=root/f'evaluation-{key}';folder.mkdir()
            probe=prepare_probe(folder,config,layer,reference,cases,candidates[key],endpoints)
            print('Starting frozen downstream comparison',key,flush=True)
            run_probes(Path(protocol['binaries']['llama-alc-functional']['path']),folder,probe,endpoints,config['gpu_layers'],config['cache_type'])
            report=verified_report(folder,protocol)
            if report['execution_metadata']!=designs[key]['balanced']['execution'] or any(r['logit_max_abs']!=0 for r in report['checkpoints']+report['replay_checks']):raise ValueError('reference integrity failed')
            if report['response_profiles'] or report['trajectory_response_profiles']:raise ValueError('unexpected sensitivity measurements')
            old=verified_report(source/f'evaluation-{key}',parent)
            lookup={(r['scenario'],r['arm'],r['step']):r for r in old['comparisons']}
            controls={'identity':'identity','geometry_full':'full_ridge','geometry_r4':'pca_r4','geometry_r8':'pca_r8'}
            for row in report['comparisons']:
                if row['arm'] not in controls:continue
                cached=lookup[row['scenario'],controls[row['arm']],row['step']]
                if {k:v for k,v in row.items() if k!='arm'}!={k:v for k,v in cached.items() if k!='arm'}:raise ValueError('geometric/identity output differs from cached native control')
            reports[key]=report;print('Completed downstream comparison and exact cached-control check',key,flush=True)
    batches=transfer_batches(root,protocol);selection=evaluate_batches(batches)
    old_batches=transfer_batches(source,parent)
    for batch in old_batches:
        batch['artifacts']={name:item for name,item in batch['artifacts'].items() if name not in ('full_ridge','pca_r4','pca_r8')}
        batch['geometric']={name:item for name,item in batch['geometric'].items() if name in batch['artifacts']}
    combined=evaluate_batches(batches+old_batches)
    verify_bindings(bindings)
    for item in protocol['binaries'].values():
        if digest(Path(item['path']))!=item['sha256']:raise ValueError('execution binary changed')
    verify_sources(protocol['sources'])
    for tag,binding in captures.items():
        path=Path(binding['path'])
        if digest(path/'observed.jsonl')!=binding['observed_sha256'] or digest(path/'provenance.json')!=binding['provenance_sha256']:raise ValueError('cached capture changed')
    for model in protocol['configs']:
        if digest(Path(model['model']))!=model['model_sha256']:raise ValueError('original model changed')
    if digest(root/'evaluation-cases.jsonl')!=protocol['cases']['evaluation']:raise ValueError('case file changed')
    for artifacts in candidates.values():
        for item in artifacts.values():verify_artifact(item)
    write(root/'representation-selection.json',selection);write(root/'combined-selection.json',combined)
    write(root/'results.json',{'schema':'alc-context-downstream-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'representation_selection':selection,'combined_selection':combined,'reports':reports,
        'cached_geometric_outputs_identical':True,'elapsed_seconds':time.perf_counter()-start,'production_eligible':False})
    print('Frozen context downstream sweep complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('measurements','learners','output'):parser.add_argument(name,type=Path)
    args=parser.parse_args()
    for name in ('measurements','learners','output'):setattr(args,name,getattr(args,name).resolve())
    run(args)
