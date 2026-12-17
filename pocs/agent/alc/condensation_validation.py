"""Frozen finite-metric condensation comparison after independent measurement gates."""
import argparse
import json
from pathlib import Path
import shutil
import time
import numpy as np
from calibration_cases import verify
from calibration_validation import capture, error_rows, write
from conditioning import snapshot_sources
from experiment import digest, ridge, effective_rank
from functional import endpoint_choices, run_probes
from representation_evaluation import register_policy,registered_policy,evaluate_batches,condensation_batches
from functional_condensation_math import metric_apply, weighted_residual_fit, metric_decoder, functional_latent_fit

ARMS=['identity','full_ridge','weighted_full','pca','weighted_pca','functional_latent','archived_ridge','archived_compact']
RANKS=[4,8]


from artifacts.predictors import export_model, predict


def training_metric(report, basis, model):
    weights=[]
    for profile in report['response_profiles']:
        numerator=np.zeros(len(basis));denominator=np.zeros(len(basis))
        for error in profile['errors']:
            if error['name'] not in ('ridge','compact'):continue
            for i,(coefficient,curve) in enumerate(zip(error['coefficients'],profile['profile']['curves'])):
                amplitudes=np.array(curve['amplitudes'])
                if abs(coefficient)>amplitudes[-1]:raise ValueError('unsupported training metric amplitude')
                responses=curve['positive_kl'] if coefficient>=0 else curve['negative_kl']
                observed=float(np.interp(coefficient**2,np.r_[0.,amplitudes**2],np.r_[0.,responses]))
                numerator[i]+=observed;denominator[i]+=coefficient**2
        weights.append(model['response_scale']*np.divide(numerator,denominator,out=np.zeros_like(numerator),where=denominator>0))
    weights=np.asarray(weights);outside=model['outside_scale']
    positive=np.r_[weights[weights>0],outside if outside>0 else []]
    if not len(positive):raise ValueError('no positive finite functional metric')
    floor=float(np.median(positive)*1e-4)
    weights=np.maximum(weights,floor);outside=max(outside,floor)
    normalization=float((np.mean(weights,axis=0).sum()+(basis.shape[1]-len(basis))*outside)/basis.shape[1])
    return weights/normalization,outside/normalization,{'floor':floor,'normalization':normalization,'floor_fraction':1e-4}


def fit_scope(root,source,config,layer,rank,design):
    key=f"{config['tag']}-L{layer}";folder=root/f'fit-{key}-r{rank}';folder.mkdir()
    _,rows=error_rows(config,source/f"capture-train-{config['tag']}",layer)
    report=json.loads((source/f'train-{key}/report.json').read_text())
    order=[row['scenario'] for row in report['response_profiles']]
    before=np.array([rows[s]['row']['before'] for s in order]);after=np.array([rows[s]['state'] for s in order])
    delta=after-before;xm=before.mean(axis=0);ym=delta.mean(axis=0);scale=float(np.sqrt(np.mean((before-xm)**2)))
    if scale<=0:raise ValueError('degenerate fitting inputs')
    x=np.c_[(before-xm)/scale,np.ones(len(before))];y=delta-ym
    basis=np.load(design['basis_path'],allow_pickle=False)
    model=json.loads((source/f'calibration-{key}-stage-3/models.json').read_text())['response']
    weights,outside,metric_receipt=training_metric(report,basis,model)
    penalty=.01;start=time.perf_counter();raw=ridge(x,y,penalty)
    weighted=weighted_residual_fit(x,y,basis,weights,outside,penalty)
    _,singular,unweighted_vectors=np.linalg.svd(y,full_matrices=False)
    if singular[rank-1]<=singular[0]*1e-8:raise ValueError('noncollapsed rank unavailable')
    decoder=unweighted_vectors[:rank];ordinary=ridge(x,y @ decoder.T,penalty)
    teacher,wd,weighted_singular=metric_decoder(y,basis,weights.mean(axis=0),outside,rank)
    targets=metric_apply(y,basis,np.sqrt(weights.mean(axis=0)),np.sqrt(outside)) @ teacher
    we=ridge(x,targets,penalty)
    fe,fd=functional_latent_fit(x,y,wd,basis,weights,outside,penalty)
    variants={'full_ridge':{'raw':raw},'weighted_full':{'raw':weighted},'pca':{'encoder':ordinary,'decoder':decoder},
        'weighted_pca':{'encoder':we,'decoder':wd},'functional_latent':{'encoder':fe,'decoder':wd}}
    metadata={};normalization={'input_mean':xm,'target_mean':ym,'input_scale':np.array(scale)}
    for name,values in variants.items():
        receipt,parameters=export_model(folder,name,{**normalization,**values})
        predicted=np.array([predict(parameters,b) for b in before]);errors=predicted-delta
        receipt.update(training_geometric_mse=float(np.mean(errors**2)),
            training_finite_metric_loss=float(np.mean(np.sum(errors*metric_apply(errors,basis,weights,outside),axis=1))),
            training_prediction_effective_rank=effective_rank(np.linalg.svd(predicted-predicted.mean(axis=0),compute_uv=False)))
        metadata[name]=receipt
    if len({metadata[n]['parameter_bytes'] for n in ('pca','weighted_pca','functional_latent')})!=1:raise ValueError('compact budget mismatch')
    stability={}
    for label,reference in (('pca',decoder),('weighted_pca',wd)):
        q=np.linalg.qr(reference.T,mode='reduced')[0];cosines=[];overlaps=[]
        for omitted in range(len(y)):
            keep=np.arange(len(y))!=omitted
            sub=y[keep]-y[keep].mean(axis=0)
            if label=='pca':
                _,_,vectors=np.linalg.svd(sub,full_matrices=False);candidate=vectors[:rank]
            else:
                _,candidate,_=metric_decoder(sub,basis,weights[keep].mean(axis=0),outside,rank)
            other=np.linalg.qr(candidate.T,mode='reduced')[0]
            singular_angles=np.linalg.svd(q.T @ other,compute_uv=False)
            cosines.append(float(np.min(singular_angles)));overlaps.append(float(np.mean(singular_angles**2)))
        stability[label]={'leave_one_fitting_context_out_minimum_principal_cosine':min(cosines),
            'mean_subspace_overlap':float(np.mean(overlaps)),
            'scope':'decoder subspace under fitting-context removal with fixed measurement basis; not broad model stability'}
    metadata['fit']={'decoder_stability':stability,'seconds':time.perf_counter()-start,'rank':rank,'observations':len(x),'training_scenarios':order,
        'penalty':penalty,'input_scale':scale,'metric':metric_receipt,'outside_weight':outside,
        'direction_weights':weights.tolist(),'functional_solver':fd,'target_singular_values':singular.tolist(),
        'weighted_target_singular_values':weighted_singular.tolist(),'teacher_encoder_equivalence':
        'fixed weighted PCA teacher with closed-form latent regression equals the corresponding weighted output projection; counted once'}
    write(folder/'fit.json',metadata)
    return metadata


def prepare(root,source,config,capture_root,layer,rank,design,fits):
    manifest,rows=error_rows(config,capture_root,layer)
    if {k:manifest[k] for k in design['execution']}!=design['execution']:raise ValueError('execution mismatch')
    cases={r['scenario']:r for r in map(json.loads,(root/'condensation_final-cases.jsonl').read_text().splitlines())}
    endpoints=endpoint_choices(capture_root/'observed.jsonl',cases,verify)
    parameters={}
    for name in ('full_ridge','weighted_full','pca','weighted_pca','functional_latent'):
        item=fits[name]
        if digest(Path(item['path']))!=item['sha256']:raise ValueError('frozen learner changed')
        with np.load(item['path'],allow_pickle=False) as archive:parameters[name]=dict(archive)
    folder=root/f"evaluation-{config['tag']}-L{layer}-r{rank}";folder.mkdir()
    protocol={'schema':'alc-functional-probes.v1','model_path':config['model'],'model_sha256':config['model_sha256'],
        'architecture':manifest['architecture'],'width':manifest['width'],'patch_layer':layer+1,'horizon':3,
        'scenarios':len(rows),'arm_names':ARMS,'sensitivity_pairs_per_scenario':0,'prefix_replay':'state_seq',
        'scoring_partitions':sorted({c['split'] for c in cases.values()}),'measure_response_profile':False,
        'task_metric':'eight authored rules, labels only in harness; reference-forced continuation'}
    metrics={name:[] for name in parameters};predictions={name:[] for name in parameters}
    with (folder/'probes.jsonl').open('w') as stream:
        stream.write(json.dumps(protocol)+'\n')
        for scenario,row in sorted(rows.items()):
            before=np.array(row['row']['before']);state=row['state'];actual=state-before
            values={'identity':state,'archived_ridge':(state+row['errors']['ridge']).astype(np.float32),
                    'archived_compact':(state+row['errors']['compact']).astype(np.float32)}
            for name,p in parameters.items():
                delta=predict(p,before);values[name]=(before+delta).astype(np.float32)
                error=values[name].astype(float)-state
                metrics[name].append({'scenario':scenario,'residual_mse':float(np.mean(error**2)),
                    'relative_error_norm':float(np.linalg.norm(error)/np.linalg.norm(state))})
                predictions[name].append(delta)
            stream.write(json.dumps({'scenario':scenario,'split':row['row']['split'],'text':cases[scenario]['text'],
                'tokens':row['tokens'],'reference_after':state.tolist(),'choice_tokens':endpoints[scenario]['choice_tokens'],
                'choices_text':cases[scenario]['choices_text'],'arms':[{'name':name,'values':values[name].tolist()} for name in ARMS],
                'sensitivity_pairs':[]},allow_nan=False)+'\n')
    write(folder/'geometric.json',{'rows':metrics,'prediction_effective_rank':{n:effective_rank(np.linalg.svd(np.array(v)-np.mean(v,axis=0),compute_uv=False)) for n,v in predictions.items()}})
    return folder,protocol,endpoints


def run(args):
    source=args.measurements.resolve();root=args.output.resolve();root.mkdir(parents=True,exist_ok=False)
    previous=json.loads((source/'protocol.json').read_text());results=json.loads((source/'results.json').read_text())
    passed=[k for k,v in results['groups'].items() if v['independent_ranking_gate_passed']]
    if not passed:raise ValueError('no scope passed the independent measurement gate')
    designs=json.loads((source/'measurement-lock.json').read_text())
    shutil.copyfile(source/'condensation_final-cases.jsonl',root/'condensation_final-cases.jsonl')
    protocol={'schema':'alc-finite-condensation-protocol.v1','measurement_protocol_sha256':digest(source/'protocol.json'),
        'measurement_results_sha256':digest(source/'results.json'),'passed_scopes':passed,'ranks':RANKS,'ridge_penalty':.01,
        'fit_partition':'existing independent fitting16 endpoints, shared by every new learner',
        'final_cases_sha256':digest(root/'condensation_final-cases.jsonl'),'sources':snapshot_sources(root),
        'binaries':previous['binaries'],'configs':previous['configs'],
        'metric':'training error signed finite curves, fitted a/b, positive median*1e-4 floor, mean trace normalization',
        'primary_comparisons':'weighted_pca and functional_latent against pca at identical rank and FP32 bytes; weighted_full against full_ridge',
        'no_final_selection':'fixed ranks4,8; all learners frozen before any reserved final capture; no tuning on final outcomes',
        'production_eligible':False,'uncertainty':'old bound calibrated on archived error methods does not cover new learner errors',
        'jepa_scope':'fixed teacher representation prediction; no EMA or learned target encoder claim'}
    protocol['representation_selection_policy']=register_policy(root,getattr(args,'selection_policy',None))
    write(root/'protocol.json',protocol);fits={}
    for config in previous['configs']:
        for layer in previous['layers']:
            key=f"{config['tag']}-L{layer}"
            if key not in passed:continue
            for rank in RANKS:fits[f'{key}-r{rank}']=fit_scope(root,source,config,layer,rank,designs[key])
    write(root/'learner-lock.json',fits);print('All learners frozen before reserved final capture',flush=True)
    reports={}
    for config in previous['configs']:
        if not any(k.startswith(config['tag']+'-L') for k in passed):continue
        cap=capture(root,config,'condensation_final',previous['binaries'])
        for layer in previous['layers']:
            key=f"{config['tag']}-L{layer}"
            if key not in passed:continue
            for rank in RANKS:
                scope=f'{key}-r{rank}'
                folder,manifest,endpoints=prepare(root,source,config,cap,layer,rank,designs[key],fits[scope])
                run_probes(Path(previous['binaries']['llama-alc-functional']['path']),folder,manifest,endpoints,config['gpu_layers'],config['cache_type'])
                report=json.loads((folder/'report.json').read_text())
                if report['execution_metadata']!=designs[key]['execution'] or any(x['logit_max_abs']!=0 for x in report['checkpoints']+report['replay_checks']) or any(x['logit_max_abs']!=0 for x in report['comparisons'] if x['arm']=='identity'):
                    raise ValueError('condensation reference integrity failed')
                reports[scope]={'scores':report['scores'],'completion':report['completion'],
                    'geometric':json.loads((folder/'geometric.json').read_text()),'fit':fits[scope]}
                print('Condensation final complete',scope,flush=True)
    for name,value in protocol['sources'].items():
        if digest(Path(__file__).parent/name)!=value:raise ValueError('condensation source changed')
    for item in protocol['binaries'].values():
        if digest(Path(item['path']))!=item['sha256']:raise ValueError('condensation binary changed')
    for config in protocol['configs']:
        if digest(Path(config['model']))!=config['model_sha256']:raise ValueError('original model changed')
    for scope,items in fits.items():
        for name,item in items.items():
            if name!='fit' and digest(Path(item['path']))!=item['sha256']:raise ValueError('learner changed during final')
    selection=evaluate_batches(condensation_batches(root,reports),registered_policy(root,protocol['representation_selection_policy']))
    write(root/'representation-selection.json',selection)
    write(root/'results.json',{'representation_selection':selection,'schema':'alc-finite-condensation-results.v1','groups':reports,'protocol_sha256':digest(root/'protocol.json'),'production_eligible':False})
    print('Finite condensation study complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('measurements',type=Path);parser.add_argument('output',type=Path)
    parser.add_argument('--selection-policy',type=Path,help='explicit Pareto objectives/limits; omitted means frontier only')
    run(parser.parse_args())
