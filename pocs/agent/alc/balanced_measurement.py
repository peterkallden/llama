"""Equal-budget observation bases, paired raw control and measured Pareto reporting."""
import argparse
import copy
import json
from pathlib import Path
import shutil
import numpy as np
import measurement_transfer as transfer
from calibration_cases import fixtures,verify
from calibration_validation import write,fit_stage,predictions,evaluate
from conditioning import snapshot_sources
from experiment import digest
from functional import run_probes,summarize
from functional_condensation_math import balanced_group_basis
from representation_evaluation import register_policy,registered_policy,evaluate_batches,transfer_batches,verify_artifact
from sensitivity import rank_correlation

METHODS=('response','rotated','geometry','span_isotropic','context_only')
DESIGNS=('balanced','raw')
METRICS=transfer.METRICS


from evaluation.records import verified_report


def register(args):
    root=args.output;root.mkdir(parents=True,exist_ok=False)
    old=json.loads((args.raw_study/'protocol.json').read_text());old_designs=json.loads((args.raw_study/'measurement-lock.json').read_text())
    for item in old['binaries'].values():
        if digest(Path(item['path']))!=item['sha256']:raise ValueError('raw reference execution binary changed')
    for models in old['candidates'].values():
        for item in models.values():verify_artifact(item)
    known=[row for rows in fixtures().values() for row in rows]
    for source in [args.raw_study/'evaluation-cases.jsonl',*args.exclude_cases]:
        known.extend(map(json.loads,source.read_text().splitlines()))
    questions={row['text'].split('\nA:')[0] for row in known}
    final=fixtures((('balanced_evaluation',16,800),))['balanced_evaluation']
    if any(row['text'].split('\nA:')[0] in questions for row in final):raise ValueError('final question reused')
    for row in final:row['split']='evaluation';verify(row)
    for role in ('train','calibration'):
        if digest(args.raw_study/f'{role}-cases.jsonl')!=old['cases'][role]:raise ValueError('reused case file changed')
        shutil.copyfile(args.raw_study/f'{role}-cases.jsonl',root/f'{role}-cases.jsonl')
    (root/'evaluation-cases.jsonl').write_text(''.join(json.dumps(row)+'\n' for row in final))
    raw=root/'raw';raw.mkdir()
    for role in ('train','calibration','evaluation'):shutil.copyfile(root/f'{role}-cases.jsonl',raw/f'{role}-cases.jsonl')
    reused={}
    for key in old['scopes']:
        for role in ('train','calibration'):
            folder=args.raw_study/f'{role}-{key}';verified_report(folder,old)
            reused[f'{role}-{key}']={'path':str(folder.resolve()),'report_sha256':digest(folder/'report.json'),
                'results_sha256':digest(folder/'results.jsonl'),'probes_sha256':digest(folder/'probes.jsonl'),'provenance_sha256':digest(folder/'provenance.json')}
    protocol={'schema':'alc-balanced-measurement-protocol.v1','configs':old['configs'],'scopes':old['scopes'],
        'candidates':old['candidates'],'binaries':old['binaries'],'sources':snapshot_sources(root),
        'cases':{role:digest(root/f'{role}-cases.jsonl') for role in ('train','calibration','evaluation')},
        'excluded_case_files':{str(path.resolve()):digest(path) for path in args.exclude_cases},
        'reused_captures':old['reused_captures'],'reused_raw_measurements':reused,
        'raw_producer_protocol_sha256':digest(args.raw_study/'protocol.json'),
        'raw_design_lock_sha256':digest(args.raw_study/'measurement-lock.json'),
        'raw_designs':old_designs,'raw_model_files':{f'{key}:{metric}':{'path':str((args.raw_study/metric/f'calibration-{key}-stage-2/models.json').resolve()),
            'sha256':digest(args.raw_study/metric/f'calibration-{key}-stage-2/models.json')} for key in old['scopes'] for metric in METRICS},
        'basis':'four directions of equal-trace per-byte-budget compact fitting-error covariance; no row or task weighting',
        'scales':'identical frozen candidate-derived grids from raw design; balancing is the changed design variable',
        'profile_rank':4,'callbacks_per_profile':42,'decode_frames_per_callback':4,
        'methods':METHODS,'primary_errors':transfer.PRIMARY,'diagnostic_errors':['dense_random','inspan_mixture'],
        'calibration_config':old['calibration_config'],'bootstrap':old['bootstrap'],
        'criteria':{'common_context_coverage':.8,'minimum_contexts':12,'minimum_spearman':.5,
            'functional_prediction':'method beats geometry with positive paired 90% lower rank-difference endpoint',
            'span_weighting':'response or span_isotropic also beats context_only',
            'axis_weighting':'response also beats span_isotropic and rotated coefficients',
            'legacy_axis_gate':'original response-vs-geometry-and-rotated gate, unchanged and reported separately'},
        'case_scope':'same eight authored families, new base800 final values; reused fitting16/calibration24 roles',
        'paired_design_check':'primary native comparisons identical for both bases on every final context/step',
        'production_eligible':False,'learners_frozen':True}
    protocol['representation_selection_policy']=register_policy(root,args.selection_policy)
    write(root/'protocol.json',protocol)
    return protocol


def build_designs(root,key,config,protocol):
    layer=int(key.rsplit('-L',1)[1]);cap=Path(protocol['reused_captures'][f"train-{config['tag']}"]['path'])
    manifest,records=transfer.rows_for(config,cap,layer,protocol['candidates'][key])
    sizes=sorted({protocol['candidates'][key][name]['parameter_bytes'] for name in transfer.COMPACT})
    groups=[np.stack([row['errors'][name] for _,row in sorted(records.items()) for name in transfer.COMPACT if protocol['candidates'][key][name]['parameter_bytes']==size]) for size in sizes]
    balanced,diagnostics=balanced_group_basis(groups,4)
    old=protocol['raw_designs'][key]
    if digest(Path(old['basis_path']))!=old['basis_sha256']:raise ValueError('raw basis changed')
    raw=np.load(old['basis_path'],allow_pickle=False)
    if {k:manifest[k] for k in old['execution']}!=old['execution']:raise ValueError('fitting reference execution changed')
    output={};total=sum(float(np.sum(g*g)) for g in groups)
    for kind,basis in (('balanced',balanced),('raw',raw)):
        folder=root/f'design-{kind}-{key}';folder.mkdir();path=folder/'basis.npy';np.save(path,basis,allow_pickle=False)
        captured=[float(np.sum((g @ basis.T)**2)/np.sum(g*g)) for g in groups]
        output[kind]={'key':f"{config['model_sha256']}:{layer}:{digest(root/'protocol.json')}:{kind}:{digest(path)}",
            'basis_path':str(path.resolve()),'basis_sha256':digest(path),'scales':old['scales'],'execution':old['execution'],
            'budget_bytes':sizes,'group_raw_energy_fractions':[float(np.sum(g*g))/total for g in groups],
            'group_captured_energy':captured,'equal_budget_captured_energy':float(np.mean(captured)),
            'raw_captured_energy':sum(c*float(np.sum(g*g)) for c,g in zip(captured,groups))/total,
            'balanced_svd':diagnostics if kind=='balanced' else None}
        write(folder/'design.json',output[kind])
    return output


def rekey(report,key):
    result=copy.deepcopy(report)
    for row in result['response_profiles']+result.get('trajectory_response_profiles',[]):row['profile']['key']=key
    return result


def score_estimators(report,models,design):
    values={method:predictions(report,models[method],method,design,transfer.PRIMARY)[0] for method in METHODS}
    actual=predictions(report,models['response'],'response',design,transfer.PRIMARY)[1]
    for method,rows in values.items():
        valid=np.isfinite(rows).all(axis=1);validation=models[method]['validation']
        if int(sum(valid))!=validation['eligible_contexts']:raise ValueError('native numeric domain mismatch')
        if valid.any() and not np.isclose(np.mean(np.abs(rows[valid]-actual[valid])),validation['mae'],rtol=1e-9,atol=1e-12):raise ValueError('native point-prediction mismatch')
    eligible=np.all(np.stack([np.isfinite(v).all(axis=1) for v in values.values()]),axis=0);ids=np.where(eligible)[0]
    ranks={m:rank_correlation(v[eligible].ravel(),actual[eligible].ravel()) if len(ids) else None for m,v in values.items()}
    pairs=[('response','geometry'),('response','rotated'),('response','span_isotropic'),('response','context_only'),
        ('span_isotropic','geometry'),('span_isotropic','context_only'),('context_only','geometry')]
    differences={f'{a}-minus-{b}':[] for a,b in pairs};rng=np.random.default_rng(113)
    if len(ids)>=2:
        for _ in range(1000):
            chosen=rng.choice(ids,len(ids));target=actual[chosen].ravel()
            sampled={m:rank_correlation(v[chosen].ravel(),target) for m,v in values.items()}
            for a,b in pairs:
                if sampled[a] is not None and sampled[b] is not None:differences[f'{a}-minus-{b}'].append(sampled[a]-sampled[b])
    intervals={pair:np.quantile(v,[.05,.95]).tolist() if len(v)>=900 else None for pair,v in differences.items()}
    def beats(a,b):
        interval=intervals[f'{a}-minus-{b}']
        ra,rb=ranks[a],ranks[b]
        return ra is not None and rb is not None and ra>rb and interval is not None and interval[0]>0
    common=len(ids)>=12 and len(ids)/len(actual)>=.8
    forecast={}
    for method in ('response','span_isotropic','context_only'):
        rank=ranks[method]
        forecast[method]=bool(common and models[method]['ranking_valid'] and rank is not None and rank>=.5 and beats(method,'geometry'))
    spatial={m:bool(forecast[m] and beats(m,'context_only')) for m in ('response','span_isotropic')}
    axis=bool(spatial['response'] and beats('response','span_isotropic') and beats('response','rotated'))
    return {'matched_contexts':len(ids),'contexts':len(actual),'matched_context_coverage':len(ids)/len(actual),
        'rank_correlation':ranks,'paired_context_bootstrap_90ci_rank_difference':intervals,
        'functional_prediction_passed':forecast,'span_weighting_passed':spatial,'axis_weighting_passed':axis,
        'actual_primary_kl':actual.tolist(),'predicted_primary_kl':{m:[[None if not np.isfinite(x) else float(x) for x in row] for row in v] for m,v in values.items()}}


def run(args):
    root=args.output;protocol=register(args);designs={};reports={};stages={}
    roots={'balanced':root,'raw':root/'raw'}
    for variant in DESIGNS:
        for metric in METRICS:(roots[variant]/metric).mkdir()
    for config in protocol['configs']:
        for key in protocol['scopes']:
            if key.startswith(config['tag']+'-L'):designs[key]=build_designs(root,key,config,protocol)
    write(root/'measurement-lock.json',designs)
    def phase(variant,config,key,role,cap=None):
        layer=int(key.rsplit('-L',1)[1]);design=designs[key][variant];destination=roots[variant]
        if variant=='raw' and role!='evaluation':
            binding=protocol['reused_raw_measurements'][f'{role}-{key}'];report=json.loads((Path(binding['path'])/'report.json').read_text())
            folder=destination/f'{role}-{key}';folder.mkdir();write(folder/'report.json',report);write(folder/'reused-measurement.json',binding)
        else:
            folder,declaration,endpoints=transfer.prepare(destination,args.raw_study,config,role,cap,layer,design,protocol)
            run_probes(Path(protocol['binaries']['llama-alc-functional']['path']),folder,declaration,endpoints,config['gpu_layers'],config['cache_type'])
            report=json.loads((folder/'report.json').read_text())
        if report['execution_metadata']!=design['execution'] or any(r['logit_max_abs']!=0 for r in report['checkpoints']+report['replay_checks']) or any(r['logit_max_abs']!=0 for r in report['comparisons'] if r['arm']=='identity'):
            raise ValueError('reference integrity failed')
        report=rekey(report,design['key'])
        for metric in METRICS:
            scope=f'{variant}:{key}:{metric}';reports.setdefault(scope,{})[role]=transfer.metric_report(report,metric)
            model=fit_stage(destination/metric,config,layer,design,protocol,reports[scope],transfer.PRIMARY,METHODS)
            if scope in stages:
                fields=('response_scale','outside_scale') if role=='calibration' else ('response_scale','outside_scale','upper_margin')
                if any(model[m][f]!=stages[scope][m][f] for m in METHODS for f in fields):raise ValueError('locked numerical coefficient or margin changed')
            stages[scope]=model
            if variant=='raw' and role=='calibration':
                old=json.loads(Path(protocol['raw_model_files'][f'{key}:{metric}']['path']).read_text())
                if any(model[m][f]!=old[m][f] for m in ('response','rotated','geometry') for f in ('response_scale','outside_scale','upper_margin')):raise ValueError('legacy raw calibration did not reproduce exactly')
        print('balanced sweep',variant,role,key,'complete',flush=True)
    for role in ('train','calibration'):
        for config in protocol['configs']:
            cap=Path(protocol['reused_captures'][f"{role}-{config['tag']}"]['path'])
            for key in protocol['scopes']:
                if key.startswith(config['tag']+'-L'):
                    phase('raw',config,key,role);phase('balanced',config,key,role,cap)
        write(root/('coefficient-lock.json' if role=='train' else 'calibration-lock.json'),stages)
    print('All bases, common scales, coefficients and margins locked before base800 final capture',flush=True)
    results={}
    for config in protocol['configs']:
        keys=[key for key in protocol['scopes'] if key.startswith(config['tag']+'-L')]
        if not keys:continue
        cap=transfer.capture(root,config,'evaluation',protocol['binaries'])
        for key in keys:
            for variant in DESIGNS:
                phase(variant,config,key,'evaluation',cap)
                for metric in METRICS:
                    scope=f'{variant}:{key}:{metric}';layer=int(key.rsplit('-L',1)[1])
                    value=score_estimators(reports[scope]['evaluation'],stages[scope],designs[key][variant])
                    value['legacy_evaluation']=evaluate(roots[variant]/metric,config,layer,stages[scope],reports[scope],designs[key][variant],transfer.PRIMARY)
                    results[scope]=value;write(roots[variant]/metric/f'score-{key}.json',value)
                    print('FINAL',scope,'ranks',value['rank_correlation'],'prediction',value['functional_prediction_passed'],'span',value['span_weighting_passed'],'axes',value['axis_weighting_passed'],flush=True)
            a=json.loads((root/f'evaluation-{key}/report.json').read_text());b=json.loads((roots['raw']/f'evaluation-{key}/report.json').read_text())
            def primary(report):return [r for r in report['comparisons'] if r['arm'] in ['identity',*transfer.PRIMARY]]
            if primary(a)!=primary(b):raise ValueError('same-context primary outputs changed between basis designs')
    transfer.check_frozen(root,protocol)
    if digest(args.raw_study/'protocol.json')!=protocol['raw_producer_protocol_sha256'] or digest(args.raw_study/'measurement-lock.json')!=protocol['raw_design_lock_sha256']:raise ValueError('raw study binding changed')
    for path,value in protocol['excluded_case_files'].items():
        if digest(Path(path))!=value:raise ValueError('reserved case file changed')
    for binding in protocol['reused_raw_measurements'].values():
        folder=Path(binding['path'])
        for name,field in (('report.json','report_sha256'),('results.jsonl','results_sha256'),('probes.jsonl','probes_sha256'),('provenance.json','provenance_sha256')):
            if digest(folder/name)!=binding[field]:raise ValueError('reused raw observation changed')
    for binding in protocol['raw_model_files'].values():
        if digest(Path(binding['path']))!=binding['sha256']:raise ValueError('raw calibration source changed')
    for key in designs:
        for design in designs[key].values():
            if digest(Path(design['basis_path']))!=design['basis_sha256']:raise ValueError('measurement basis changed')
    policy=registered_policy(root,protocol['representation_selection_policy'])
    selection=evaluate_batches(transfer_batches(root,protocol),policy);raw_selection=evaluate_batches(transfer_batches(roots['raw'],protocol),policy)
    if selection!=raw_selection:raise ValueError('measured Pareto evaluation changed although learner artifacts are frozen')
    write(root/'representation-selection.json',selection)
    write(root/'results.json',{'schema':'alc-balanced-measurement-results.v1','groups':results,'representation_selection':selection,
        'paired_primary_outputs_identical':True,'protocol_sha256':digest(root/'protocol.json'),'production_eligible':False})
    print('Balanced measurement sweep complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('raw_study','output'):parser.add_argument(name,type=Path)
    parser.add_argument('--exclude-cases',type=Path,action='append',default=[])
    parser.add_argument('--selection-policy',type=Path)
    args=parser.parse_args();args.raw_study=args.raw_study.resolve();args.output=args.output.resolve()
    run(args)
