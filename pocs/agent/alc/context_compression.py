"""Offline fixed-budget compression comparison from existing reference records.

No model execution. Actual metrics exist only for previously measured artifacts;
new artifacts receive activation diagnostics and explicitly estimated KL.
"""
import argparse
import json
from pathlib import Path
import time
import numpy as np
from evaluation.impact import radial_profile, estimate_norm_impact
from artifacts.provenance import write
from artifacts.captures import read_reference_capture
from artifacts.provenance import snapshot_sources, verify_bindings, verify_sources
from artifacts.predictors import export_model, predict
from artifacts.provenance import digest
from numerics.linear import effective_rank
from evaluation.observations import metric_report

COMPACT=[f'{name}_r{rank}' for rank in (4,8) for name in ('pca','weighted_pca','functional_latent')]
from artifacts.predictors import verify_artifact
from evaluation.records import verified_report
from sample_weighted_projection import fit_projection

METHODS=('geometry','context_endpoint','context_continuation')


def context_weights(report, relative_radius):
    contexts=report['response_profiles'];gains=[];below=0
    for context in contexts:
        p=radial_profile(context['profile']);curve=p['curves'][0];a=np.asarray(curve['amplitudes']);r=relative_radius*p['state_norm']
        if r<=0 or r>a[-1]:raise ValueError('fitting-only radius outside observed radial curve')
        below+=r<a[0]
        kl=float(np.interp(r*r,np.r_[0.,a*a],np.r_[0.,curve['positive_kl']]))
        gains.append(kl/(r*r))
    gains=np.asarray(gains);positive=gains[gains>0]
    if not len(positive) or not np.isfinite(gains).all():raise ValueError('no finite positive context gains')
    floor=float(np.median(positive)*1e-4);clipped=np.maximum(gains,floor);normalization=float(clipped.mean())
    return clipped/normalization,{'raw_gains':gains.tolist(),'floor':floor,'floor_fraction':1e-4,
        'mean_normalization':normalization,'relative_radius':relative_radius,'below_first_probe_contexts':int(below)}


def forecast(report, records, parameters, model, design):
    norms = {}
    for row in report['response_profiles']:
        record = records[row['scenario']]; before = np.asarray(record['row']['before'])
        values = (before+predict(parameters,before)).astype(np.float32).astype(float)
        norms[row['scenario']] = float(np.linalg.norm(values-record['state']))
    return estimate_norm_impact(report['response_profiles'],norms,model,design).to_dict()


def run(args):
    root=args.output;root.mkdir(parents=True,exist_ok=False);source=args.measurements
    p=json.loads((source/'protocol.json').read_text());d=json.loads((source/'measurement-lock.json').read_text())
    parent=json.loads((source/'results.json').read_text())
    if parent['protocol_sha256']!=digest(source/'protocol.json'):raise ValueError('parent binding changed')
    bindings={str(source/name):digest(source/name) for name in ('protocol.json','results.json','measurement-lock.json','calibration-lock.json')}
    for tag,binding in p['reused_captures'].items():
        path=Path(binding['path'])
        if digest(path/'provenance.json')!=binding['provenance_sha256'] or digest(path/'observed.jsonl')!=binding['observed_sha256']:raise ValueError('reused capture changed')
        bindings[str(path/'observed.jsonl')]=binding['observed_sha256']
    protocol={'schema':'alc-context-compression-offline.v1','sources':snapshot_sources(root),'parent_bindings':bindings,
        'methods':METHODS,'ranks':[4,8],'penalty':.01,'floor_fraction':1e-4,'weight_normalization':'mean one on fitting16',
        'objective':'sum_i w_i ||centered_delta_i - prediction_i||^2 + .01 ||encoder||_F^2; weighted output PCA at fixed rank',
        'normalization':'identical unweighted fitting input/target means, scale, regularized intercept and FP32 storage',
        'radius':'median whole-error/state norm across six frozen compact candidates and fitting16 contexts; capped at smallest final fitting radial knot',
        'role':'existing final base800 reused for offline diagnostics; not a new independent validation after method design',
        'execution':'no model calls, no new captures or sensitivity observations; base700 remains unused',
        'interpretation':'new candidate forecast KL is an estimate; actual behavioral Pareto includes only already measured candidates',
        'production_eligible':False}
    write(root/'protocol.json',protocol);fits={};results={};start=time.perf_counter()
    for key in p['scopes']:
        config=next(c for c in p['configs'] if key.startswith(c['tag']+'-L'));layer=int(key.rsplit('-L',1)[1])
        train_path=Path(p['reused_captures'][f"train-{config['tag']}"]['path'])
        final_path=source/f"capture-evaluation-{config['tag']}"
        train=read_reference_capture(train_path,layer,config['model_sha256']).records;final=read_reference_capture(final_path,layer,config['model_sha256']).records
        train_report=verified_report(source/f'train-{key}',p);final_report=verified_report(source/f'evaluation-{key}',p)
        order=[r['scenario'] for r in train_report['response_profiles']]
        before=np.asarray([train[s]['row']['before'] for s in order]);delta=np.asarray([train[s]['state'] for s in order])-before
        xm=before.mean(axis=0);ym=delta.mean(axis=0);scale=float(np.sqrt(np.mean((before-xm)**2)))
        x=np.c_[(before-xm)/scale,np.ones(len(before))];y=delta-ym
        normalization={'input_mean':xm,'input_scale':np.asarray(scale),'target_mean':ym}
        ratios=[]
        for row in train_report['response_profiles']:
            for e in row['errors']:
                if e['name'] in COMPACT:ratios.append(np.sqrt(e['outside_squared']+np.sum(np.asarray(e['coefficients'])**2))/row['profile']['state_norm'])
        maximum=min(min(c['amplitudes'][-1] for c in row['profile']['curves'])/row['profile']['state_norm'] for row in train_report['response_profiles'])
        radius=float(min(np.median(ratios),maximum));weights={'geometry':np.ones(len(x))};receipts={'geometry':{'weights':[1.]*len(x)}}
        for metric in ('endpoint','continuation'):
            metric_train=metric_report(train_report,metric);w,receipt=context_weights(metric_train,radius)
            weights[f'context_{metric}']=w;receipts[f'context_{metric}']={**receipt,'weights':w.tolist()}
            models_path=source/metric/f'calibration-{key}-stage-2/models.json';bindings[str(models_path)]=digest(models_path)
        for rank in (None,4,8):
            budget='full' if rank is None else f'r{rank}';folder=root/f'fit-{key}-{budget}';folder.mkdir();fit={};stats={}
            for method in METHODS:
                matrices=fit_projection(x,y,weights[method],.01,rank)
                receipt,parameters=export_model(folder,method,{**normalization,**matrices})
                verify_artifact(receipt)
                fit[method]=receipt;stats[method]={'parameter_bytes':receipt['parameter_bytes'],'activation':{},'estimated_kl':{}}
                if method=='geometry':
                    old=p['candidates'][key]['full_ridge' if rank is None else f'pca_r{rank}'];verify_artifact(old)
                    with np.load(old['path'],allow_pickle=False) as archive:original=dict(archive)
                    if set(parameters)!=set(original) or any(not np.array_equal(parameters[n],original[n]) for n in parameters):raise ValueError('geometric refit does not reproduce frozen control parameters')
                    receipt['measured_control_artifact']=old
                for role,records in (('train',train),('reused_final',final)):
                    residuals=[];predicted=[]
                    for record in records.values():
                        b=np.asarray(record['row']['before']);prediction=predict(parameters,b)
                        error=(b+prediction).astype(np.float32).astype(float)-record['state'];residuals.append(error);predicted.append(prediction)
                    array=np.asarray(residuals);predicted=np.asarray(predicted)
                    stats[method]['activation'][role]={'mse':float(np.mean(array**2)),
                        'effective_prediction_rank':effective_rank(np.linalg.svd(predicted-predicted.mean(axis=0),compute_uv=False))}
                for metric in ('endpoint','continuation'):
                    model=json.loads((source/metric/f'calibration-{key}-stage-2/models.json').read_text())['context_only']
                    stats[method]['estimated_kl'][metric]=forecast(metric_report(final_report,metric),final,parameters,model,d[key]['balanced'])
            if len({v['parameter_bytes'] for v in fit.values()})!=1:raise ValueError('size budgets differ')
            fits[f'{key}:{budget}']=fit;results[f'{key}:{budget}']=stats
        write(root/f'weights-{key}.json',{'scenario_order':order,'methods':receipts})
    write(root/'learner-lock.json',fits)
    verify_bindings(bindings)
    verify_sources(protocol['sources'])
    write(root/'input-bindings.json',bindings)
    write(root/'results.json',{'schema':'alc-context-compression-offline-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'groups':results,'learners':fits,'existing_measured_selection':parent['representation_selection'],
        'elapsed_seconds':time.perf_counter()-start,'native_model_executions':0,'production_eligible':False})
    print('Offline comparison complete; zero model executions',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('measurements',type=Path);parser.add_argument('output',type=Path)
    args=parser.parse_args();args.measurements=args.measurements.resolve();args.output=args.output.resolve();run(args)
