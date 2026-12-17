"""Frozen candidate-error scale and per-frame functional measurement validation."""
import argparse
import copy
import json
from pathlib import Path
import subprocess
import numpy as np
from evaluation.observations import metric_report
from calibration_cases import fixtures, verify
from calibration_validation import capture, error_rows, write, seed, fit_stage, evaluate
from conditioning import snapshot_sources
from condensation_validation import predict
from experiment import digest
from functional import endpoint_choices, run_probes
from representation_evaluation import register_policy,registered_policy,evaluate_batches,transfer_batches

COMPACT=[f'{name}_r{rank}' for rank in (4,8) for name in ('pca','weighted_pca','functional_latent')]
PRIMARY=['full_ridge','weighted_full',*COMPACT]
ARMS=['identity',*PRIMARY,'dense_random','inspan_mixture']
METRICS=('endpoint','continuation')


def candidates(previous, key):
    result={}
    for rank in (4,8):
        fit=json.loads((previous/f'fit-{key}-r{rank}'/'fit.json').read_text())
        for name in ('full_ridge','weighted_full','pca','weighted_pca','functional_latent'):
            if name in ('full_ridge','weighted_full') and rank==8:continue
            item=fit[name];path=Path(item['path'])
            if digest(path)!=item['sha256']:raise ValueError('frozen candidate hash mismatch')
            result[name if name in ('full_ridge','weighted_full') else f'{name}_r{rank}']=item
    return result


def rows_for(config,cap,layer,models):
    manifest,records=error_rows(config,cap,layer)
    parameters={}
    for name,item in models.items():
        path=Path(item['path'])
        if digest(path)!=item['sha256']:raise ValueError('candidate changed')
        with np.load(path,allow_pickle=False) as archive:parameters[name]=dict(archive)
    for record in records.values():
        before=np.array(record['row']['before']);state=record['state']
        record['errors']={name:(before+predict(p,before)).astype(np.float32).astype(float)-state for name,p in parameters.items()}
    return manifest,records


def design_scope(root,source,config,layer,protocol):
    key=f"{config['tag']}-L{layer}";folder=root/f'design-{key}';folder.mkdir()
    model_bindings=protocol['candidates'][key]
    cap=source/f"capture-train-{config['tag']}"
    manifest,records=rows_for(config,cap,layer,model_bindings)
    errors=np.stack([r['errors'][name] for r in records.values() for name in COMPACT])
    _,singular,vectors=np.linalg.svd(errors,full_matrices=False)
    if singular[3]<=singular[0]*1e-8:raise ValueError('collapsed fitting error basis')
    basis=vectors[:4]
    for vector in basis:
        if vector[np.argmax(np.abs(vector))]<0:vector*=-1
    ratios=[];whole=[]
    for record in records.values():
        norm=np.linalg.norm(record['state'])
        for name in COMPACT:
            error=record['errors'][name];whole.append(float(np.linalg.norm(error)/norm))
            ratios.extend((np.abs(error @ basis.T)/norm).tolist())
    positive=[value for value in ratios if value>0]
    if not positive:raise ValueError('zero fitting error projections')
    lower=float(np.quantile(positive,.1));upper=max(whole)
    document={'schema':'alc-scale-discovery-input.v1','config':protocol['discovery'],
        'observations':[{'state_norm':1.,'error_norm':lower},{'state_norm':1.,'error_norm':upper}]}
    write(folder/'discovery-input.json',document)
    subprocess.run([protocol['binaries']['llama-alc-calibrate']['path'],str(folder/'discovery-input.json'),str(folder/'discovery.json')],check=True)
    np.save(folder/'basis.npy',basis,allow_pickle=False)
    design={'key':f"{config['model_sha256']}:{layer}:{digest(root/'protocol.json')}:{digest(folder/'basis.npy')}",
        'basis_path':str((folder/'basis.npy').resolve()),'basis_sha256':digest(folder/'basis.npy'),
        'scales':json.loads((folder/'discovery.json').read_text())['scales'],
        'fitting_basis_energy_fraction':float(np.sum(singular[:4]**2)/np.sum(singular**2)),
        'compact_fitting_whole_error_ratios':whole,'component_quantile_10':lower,
        'execution':{k:manifest[k] for k in ('layer_devices','effective_n_gpu_layers','cache_type_k','cache_type_v')}}
    write(folder/'design.json',design)
    return design


def prepare(root,source,config,role,cap,layer,design,protocol):
    key=f"{config['tag']}-L{layer}";folder=root/f'{role}-{key}';folder.mkdir()
    manifest,records=rows_for(config,cap,layer,protocol['candidates'][key])
    if {k:manifest[k] for k in design['execution']}!=design['execution']:raise ValueError('execution mismatch')
    if digest(Path(design['basis_path']))!=design['basis_sha256']:raise ValueError('basis changed')
    basis=np.load(design['basis_path'],allow_pickle=False)
    cases={row['scenario']:row for row in map(json.loads,(root/f'{role}-cases.jsonl').read_text().splitlines())}
    endpoints=endpoint_choices(cap/'observed.jsonl',cases,verify)
    declaration={'schema':'alc-functional-probes.v1','model_path':config['model'],'model_sha256':config['model_sha256'],
        'architecture':manifest['architecture'],'width':manifest['width'],'patch_layer':layer+1,'horizon':3,
        'scenarios':len(records),'arm_names':ARMS,'sensitivity_pairs_per_scenario':0,'prefix_replay':'state_seq',
        'scoring_partitions':sorted({c['split'] for c in cases.values()}),'measure_response_profile':True,'profile_horizon':3,
        'profile_scales':design['scales'],'profile_rank':len(basis),'profile_key':design['key'],'profile_max_evaluations':42,
        'task_metric':'external eight-family authored scoring; frozen original-reference-forced continuation'}
    domain=[]
    with (folder/'probes.jsonl').open('w') as stream:
        stream.write(json.dumps(declaration)+'\n')
        for scenario,record in sorted(records.items()):
            state=record['state'];errors=dict(record['errors']);norm=np.linalg.norm(errors['pca_r8'])
            rng=np.random.default_rng(seed(design['key']+scenario))
            vector=rng.normal(size=len(state));vector*=norm/np.linalg.norm(vector)
            mix=rng.normal(size=len(basis));mix*=norm/np.linalg.norm(mix)
            errors.update(dense_random=vector,inspan_mixture=mix @ basis)
            values={'identity':state,**{name:(state+error).astype(np.float32).astype(float) for name,error in errors.items()}}
            for name in PRIMARY:
                error=values[name]-state;c=error @ basis.T;span=float(np.sum(c*c));total=float(np.sum(error*error))
                low=design['scales'][0]*np.linalg.norm(state);high=design['scales'][-1]*np.linalg.norm(state)
                domain.append({'scenario':scenario,'arm':name,'relative_error_norm':float(np.sqrt(total)/np.linalg.norm(state)),
                    'projected_energy_fraction':span/total if total else 0,
                    'projected_energy_below_first_fraction':float(np.sum(c[np.abs(c)<low]**2)/span) if span else 0,
                    'projected_energy_above_last_fraction':float(np.sum(c[np.abs(c)>high]**2)/span) if span else 0})
            stream.write(json.dumps({'scenario':scenario,'split':record['row']['split'],'text':cases[scenario]['text'],
                'tokens':record['tokens'],'reference_after':state.tolist(),'choice_tokens':endpoints[scenario]['choice_tokens'],
                'choices_text':cases[scenario]['choices_text'],'arms':[{'name':name,'values':values[name].tolist()} for name in ARMS],
                'sensitivity_pairs':[],'response_profile':{'key':design['key'],'basis':basis.tolist()}},allow_nan=False)+'\n')
    write(folder/'domain.json',domain)
    return folder,declaration,endpoints


def register(args):
    root=args.output;source=args.measurements;previous=args.candidates
    root.mkdir(parents=True,exist_ok=False)
    old=json.loads((source/'protocol.json').read_text());previous_protocol=json.loads((previous/'protocol.json').read_text())
    eligible=previous_protocol['passed_scopes'];models={key:candidates(previous,key) for key in eligible}
    old_cases=fixtures();new=fixtures((('transfer_evaluation',16,600),))['transfer_evaluation']
    old_prompts={c['text'].split('\nA:')[0] for cases in old_cases.values() for c in cases}
    if any(c['text'].split('\nA:')[0] in old_prompts for c in new):raise ValueError('consumed prompt reused')
    for c in new:c['split']='evaluation'
    cases={'train':old_cases['train'],'calibration':old_cases['calibration'],'evaluation':new}
    for role,rows in cases.items():(root/f'{role}-cases.jsonl').write_text(''.join(json.dumps(r)+'\n' for r in rows))
    protocol={'schema':'alc-measurement-transfer-protocol.v1','configs':old['configs'],'scopes':eligible,'candidates':models,
        'sources':snapshot_sources(root),'cases':{role:digest(root/f'{role}-cases.jsonl') for role in cases},
        'source_measurement_protocol':digest(source/'protocol.json'),'source_candidate_protocol':digest(previous/'protocol.json'),
        'binaries':{n:{'path':str((args.bin/n).resolve()),'sha256':digest(args.bin/n)} for n in ('llama-alc-functional','llama-alc-observe','llama-alc-calibrate')},
        'reused_captures':{f'{role}-{config["tag"]}':{'path':str((source/f'capture-{role}-{config["tag"]}').resolve()),
            'provenance_sha256':digest(source/f'capture-{role}-{config["tag"]}'/'provenance.json'),
            'observed_sha256':digest(source/f'capture-{role}-{config["tag"]}'/'observed.jsonl')} for config in old['configs'] for role in ('train','calibration')},
        'discovery':{'count':5,'expansion':2.,'minimum':.0001,'maximum':1.},
        'scale_observations':'positive projected-component ratio 10th percentile and maximum whole-error ratio from compact fitting errors only',
        'basis':'top four fitting compact-error SVD directions, sign canonicalized',
        'primary_errors':PRIMARY,'diagnostic_errors':['dense_random','inspan_mixture'],
        'metrics':['endpoint KL','mean per-step KL at reference-forced steps 1,2,3'],
        'callbacks_per_profile':42,'decode_frames_per_callback':4,
        'calibration_config':old['calibration_config'],
        'ranking_gate':old['ranking_gate'],'bootstrap':old['bootstrap'],
        'no_final_selection':'all frozen candidates; coefficients before calibration and margins before new final capture; no learner retraining',
        'case_scope':'new deterministic values in the same eight authored families, not new semantic task families',
        'production_eligible':False}
    protocol['representation_selection_policy']=register_policy(root,getattr(args,'selection_policy',None))
    write(root/'protocol.json',protocol)
    return protocol


def check_frozen(root,protocol):
    for name,value in protocol['sources'].items():
        if digest(Path(__file__).parent/name)!=value:raise ValueError('source changed')
    for item in protocol['binaries'].values():
        if digest(Path(item['path']))!=item['sha256']:raise ValueError('binary changed')
    for models in protocol['candidates'].values():
        for item in models.values():
            if digest(Path(item['path']))!=item['sha256']:raise ValueError('candidate changed')
    for role,value in protocol['cases'].items():
        if digest(root/f'{role}-cases.jsonl')!=value:raise ValueError('case changed')
    for item in protocol['reused_captures'].values():
        path=Path(item['path'])
        if digest(path/'provenance.json')!=item['provenance_sha256'] or digest(path/'observed.jsonl')!=item['observed_sha256']:raise ValueError('reused capture changed')
    for config in protocol['configs']:
        if digest(Path(config['model']))!=config['model_sha256']:raise ValueError('original model changed')


def run(args):
    root=args.output;protocol=register(args);designs={};reports={};stages={}
    for config in protocol['configs']:
        for key in protocol['scopes']:
            if not key.startswith(config['tag']+'-L'):continue
            layer=int(key.rsplit('-L',1)[1]);designs[key]=design_scope(root,args.measurements,config,layer,protocol)
    write(root/'measurement-lock.json',designs)
    for metric in METRICS:(root/metric).mkdir()
    def phase(config,key,role,cap):
        layer=int(key.rsplit('-L',1)[1]);folder,declaration,endpoints=prepare(root,args.measurements,config,role,cap,layer,designs[key],protocol)
        run_probes(Path(protocol['binaries']['llama-alc-functional']['path']),folder,declaration,endpoints,config['gpu_layers'],config['cache_type'])
        report=json.loads((folder/'report.json').read_text())
        if report['execution_metadata']!=designs[key]['execution'] or any(r['logit_max_abs']!=0 for r in report['checkpoints']+report['replay_checks']) or any(r['logit_max_abs']!=0 for r in report['comparisons'] if r['arm']=='identity'):
            raise ValueError('paired execution integrity failed')
        for metric in METRICS:
            scope=f'{key}:{metric}';reports.setdefault(scope,{})[role]=metric_report(report,metric)
            models=fit_stage(root/metric,config,layer,designs[key],protocol,reports[scope],PRIMARY)
            if scope in stages:
                for method in models:
                    fields=('response_scale','outside_scale') if role=='calibration' else ('response_scale','outside_scale','upper_margin')
                    if any(models[method][f]!=stages[scope][method][f] for f in fields):raise ValueError('later phase refitted a locked parameter')
            stages[scope]=models
        print('transfer',role,key,'complete',flush=True)
    for role in ('train','calibration'):
        for config in protocol['configs']:
            for key in protocol['scopes']:
                if key.startswith(config['tag']+'-L'):phase(config,key,role,args.measurements/f'capture-{role}-{config["tag"]}')
        write(root/('coefficient-lock.json' if role=='train' else 'calibration-lock.json'),stages)
    print('All measurement designs, coefficients and margins locked before new final capture',flush=True)
    results={}
    for config in protocol['configs']:
        keys=[key for key in protocol['scopes'] if key.startswith(config['tag']+'-L')]
        if not keys:continue
        cap=capture(root,config,'evaluation',protocol['binaries'])
        for key in keys:
            phase(config,key,'evaluation',cap)
            layer=int(key.rsplit('-L',1)[1])
            for metric in METRICS:
                scope=f'{key}:{metric}'
                results[scope]=evaluate(root/metric,config,layer,stages[scope],reports[scope],designs[key],PRIMARY)
                print('FINAL',scope,json.dumps({k:v for k,v in results[scope].items() if k not in ('actual_primary_kl','predicted_primary_kl')}),flush=True)
    check_frozen(root,protocol)
    selection=evaluate_batches(transfer_batches(root,protocol),registered_policy(root,protocol['representation_selection_policy']))
    write(root/'representation-selection.json',selection)
    write(root/'results.json',{'representation_selection':selection,'schema':'alc-measurement-transfer-results.v1','groups':results,'protocol_sha256':digest(root/'protocol.json'),'production_eligible':False})
    print('Measurement transfer complete',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('bin','measurements','candidates','output'):p.add_argument(name,type=Path)
    p.add_argument('--selection-policy',type=Path,help='explicit Pareto objectives/limits; omitted means frontier only')
    args=p.parse_args()
    for name in ('bin','measurements','candidates','output'):setattr(args,name,getattr(args,name).resolve())
    run(args)
