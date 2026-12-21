"""Executable, immutable repair studies over explicitly partitioned native evidence."""
import copy
import json
from pathlib import Path
from types import SimpleNamespace
from artifacts.captures import read_reference_capture
from artifacts.learning_material import key
from artifacts.predictors import export_model
from artifacts.provenance import digest, write, verify_bindings, snapshot_sources
from evaluation.growth_selection import behavioral_metrics
from learning.repair_stream import run_repair_stream
from learning.sideband import normalize_observation
from pareto import Candidate, analyze, policy_from_dict
from runtime.qualification_reference import cases_for, verify_run
from runtime.material_qualification import verification_key
from runtime.repair_learning import verified_pairs, repair_verdicts_eligible
from runtime.repair_study import study_readiness, validate_schedule
from runtime.stream_evaluation import NativeStreamEvaluator, dataset_oracle_verifier


def load_job(path):
    path=Path(path).resolve();data=json.loads(path.read_text())
    if data.get('schema')!='alc-repair-session.v1' or set(data)!={'schema','subjects','batches','config','input_bindings'}:
        raise ValueError('unsupported repair session')
    config=data['config']
    if config.get('schema')!='alc-repair-study-config.v1':raise ValueError('unsupported study config')
    if not isinstance(data['subjects'],list) or len(data['subjects'])>128 or len(data['batches'])>16:
        raise ValueError('study subject/update budget exceeded')
    if len(config['growth_dimensions'])>4:raise ValueError('growth candidate budget exceeded')
    policy=policy_from_dict(config['acceptance_policy'])
    ready=study_readiness(data['subjects'],config['requirements'])
    if ready['ready']:validate_schedule(data['subjects'],data['batches'],config['minimum_updates'])
    verify_bindings(data['input_bindings'])
    return data,policy,ready


def admit_subjects(data,binding,root):
    """Recheck native proofs and derive targets; never trust supplied target arrays."""
    subjects=copy.deepcopy(data['subjects']);adapters={};original=[];inputs={};inputs_by_chat={}
    for subject in subjects:
        if 'pair' in subject or 'case' in subject:raise ValueError('study targets must be derived from native evidence')
        folder=Path(subject['qualification_run']).resolve()
        for name in ('verification.json','request.json'):
            path=folder/name
            if data['input_bindings'].get(str(path))!=digest(path):raise ValueError('study evidence must be explicitly bound')
        request=json.loads((folder/'request.json').read_text());manifest=json.loads((folder/'verification.json').read_text())
        execution=manifest['execution_identity'];execution={k:v for k,v in execution.items() if k not in ('binaries','libraries')}
        evidence=verify_run(folder,request,execution)
        if request['binding']!=binding:raise ValueError('study model/boundary differs from active sideband')
        origin=manifest.get('origin',{})
        registration=subject.get('qualification_decision')
        if registration is not None:
            batch=Path(registration['batch']);batch_manifest=json.loads((batch/'manifest.json').read_text())
            for path,sha in ((batch/'manifest.json',data['input_bindings'].get(str(batch/'manifest.json'))),
                             (batch/'decisions.jsonl',batch_manifest['decisions_sha256'])):
                if not sha or digest(path)!=sha:raise ValueError('qualification decision binding differs')
                inputs[str(path)]=sha
            decisions=[json.loads(line) for line in (batch/'decisions.jsonl').read_text().splitlines()]
            matches=[d for d in decisions if d['candidate_key']==registration['candidate_key'] and d['decision_key']==registration['decision_key']]
            if len(matches)!=1:raise ValueError('qualified source decision missing')
            origin=matches[0]
            if (origin['status']!='approved' or origin['route'] not in ('repair','positive') or
                    origin['verification_key']!=verification_key(request) or origin['binding']!=binding or
                    origin['verification_manifest']['sha256']!=digest(folder/'verification.json') or
                    Path(origin['verification_manifest']['path']).resolve()!=folder/'verification.json'):
                raise ValueError('qualification decision does not bind source and native proof')
        source_class=origin.get('source_class','unknown')
        if subject['source_class']!=source_class:raise ValueError('source classification changed since qualification')
        producer=origin.get('producer_split')
        if producer not in ('unassigned','discovery',subject['split']):raise ValueError('producer partition is missing or incompatible')
        for field in ('task_key','family'):
            if origin.get(field) and origin[field]!=subject[field]:raise ValueError('source task/family changed')
        if origin.get('source_ref') and origin['source_ref'] not in subject['source_refs']:raise ValueError('source lineage changed')
        cases,roles=cases_for(request);positive=request.get('route')=='positive'
        role=subject.get('role','conditioned' if positive else 'baseline')
        if role not in roles or (subject['split']!='retention' and role!=('conditioned' if positive else 'baseline')):raise ValueError('invalid study role')
        if subject['split']!='retention':
            if positive:
                verdict=evidence['roles'].get('conditioned',{})
                if (set(evidence['roles'])!={'conditioned'} or verdict.get('oracle_known') is not True or verdict.get('intent_fields_match') is not True
                        or verdict.get('parser_valid') is not True or verdict.get('stop')!='eog'):raise ValueError('verified positive target required')
            elif not repair_verdicts_eligible(evidence['roles']):raise ValueError('verified repair required')
        case=copy.deepcopy(next(c for c in cases if c['scenario']==roles[role]));case['split']=subject['split'];subject['_source_scenarios']=list(roles.values())
        for source_case in cases:
            signature=key(source_case['chat'])
            if signature in inputs_by_chat and inputs_by_chat[signature]!=(subject['task_key'],subject['split']):
                raise ValueError('identical model input crosses task/partition')
            inputs_by_chat[signature]=(subject['task_key'],subject['split'])
        subject['case']=case
        capture=folder/'capture';reference=read_reference_capture(capture,binding['layer'],binding['model_sha256'],fresh=True)
        if subject['split']=='train':
            # Source partition was checked above; the execution tag is not a study partition.
            records=copy.deepcopy(reference.records)
            for record in records.values():record['row']['split']='train'
            if positive:
                row=reference.records[roles['conditioned']]
                subject['pair']={'kind':'verified_positive_state','partition':'train','binding':copy.deepcopy(binding),
                    'base_scenario':roles['conditioned'],'view_scenario':roles['conditioned'],'base_before':row['row']['before'],
                    'target_after':row['state'].tolist(),'base_capture_sha256':digest(capture/'observed.jsonl'),
                    'target_capture_sha256':digest(capture/'observed.jsonl'),
                    'positive_evidence':{'passed':True,'receipt_sha256':digest(folder/'verification.json'),'source_ref':subject['source_refs'][0]}}
            else:
                link={'split':'train','roles':roles,'source_id':origin.get('source_ref') or subject['id'],
                    'source_ref':subject['source_refs'][0],'material_id':subject['id'],'group':subject['family'],
                    'verifier_sha256':request['verifier_sha256']}
                scores={roles[r]:v for r,v in evidence['roles'].items()}
                pairs,rejected=verified_pairs([link],SimpleNamespace(manifest=reference.manifest,records=records),scores,binding,
                    digest(capture/'observed.jsonl'),digest(folder/'verification.json'))
                if len(pairs)!=1 or rejected:raise ValueError('training repair admission failed')
                subject['pair']=pairs[0]
            for scenario in roles.values():
                row=reference.records[scenario]['row']
                observation={'id':key({'capture':digest(capture/'observed.jsonl'),'scenario':scenario}),
                    'source':{'kind':'original_reference',**binding,'scenario':scenario,'task_key':subject['task_key'],'family':subject['family']},'before':row['before'],'after':row['after']}
                original.append(normalize_observation(observation,binding))
        protocol={'model':execution['model'],'model_sha256':binding['model_sha256'],
            'functional':execution['functional'],'functional_sha256':digest(Path(execution['functional'])),
            'binding':binding,'capture_parent':{'model':execution['model'],'model_sha256':binding['model_sha256'],
                'prior_config':{'binding':binding},'max_prompt_tokens':execution['max_prompt_tokens']},
            'execution':execution,'response_tokens':execution['response_tokens'],'timeout_seconds':execution['timeout_seconds'],
            'reference_execution':json.loads((folder/'native/report.json').read_text())['execution'],
            'verifier_binary':execution['oracle'],'links':[{'roles':roles,'verifier':request['verifier'],'verifier_sha256':request['verifier_sha256']}],
            'input_bindings':manifest['input_bindings']}
        adapters[subject['id']]={'protocol':protocol,'capture':str(capture)}
        inputs.update(manifest['input_bindings'])
        inputs.update({str(folder/name):sha for name,sha in manifest['artifacts'].items()})
        inputs[str(folder/'verification.json')]=digest(folder/'verification.json')
    write(root/'admission.json',{'subjects':subjects,'original_observations':original})
    return subjects,adapters,original,inputs


class EvidenceEvaluator:
    """Reuse the native evaluator per bound capture; no merged/relabelled capture."""
    def __init__(self,root,adapters,parent_artifact):
        self.adapters={}
        for identity,value in adapters.items():
            protocol={**value['protocol'],'parent_artifact':parent_artifact}
            self.adapters[identity]=NativeStreamEvaluator(root/('subject-'+key(identity)[:20]),protocol,value['capture'],dataset_oracle_verifier(protocol))

    def __call__(self,models,subjects,phase):
        result={name:[] for name in models}
        for subject in subjects:
            measured=self.adapters[subject['id']](models,[subject],phase)
            for name in models:result[name].extend(measured[name])
        return result


def validate_locked(final_rows,calibration_rows,subjects,size,policy):
    """Veto one locked candidate; final results never choose a replacement."""
    expected={s['id'] for s in subjects if s['split']=='evaluation'}
    if {r['case_id'] for r in final_rows}!=expected or len(final_rows)!=len(expected) or any(r['split']!='evaluation' or r['cohort']!='repair' for r in final_rows):
        raise ValueError('publication validation coverage differs')
    rows=[{**r,'split':'calibration'} for r in final_rows]
    retention=[copy.deepcopy(r) for r in calibration_rows if r['split']=='retention']
    if {r['case_id'] for r in retention}!={s['id'] for s in subjects if s['split']=='retention'}:raise ValueError('retention validation coverage differs')
    metrics=behavioral_metrics(rows+retention)
    result=analyze([Candidate('locked',size,metrics)],policy)
    return {'accepted':result['selected']=='locked','metrics':metrics,'rejected':result['rejected'],
        'scope':'locked final repairs and calibration retention; no final-set alternative selection'}


def run_session(job_path,output,parameters,binding,original_replay,repair_replay=None,evaluator_factory=EvidenceEvaluator,admit=admit_subjects):
    data,policy,ready=load_job(job_path);output=Path(output);output.mkdir(parents=True,exist_ok=False)
    bindings={str(Path(job_path).resolve()):digest(job_path),**data['input_bindings']}
    sources=snapshot_sources(output);write(output/'job.json',data)
    if not ready['ready']:
        result={'schema':'alc-repair-session-results.v1','readiness':ready,'updates':[],'selected':None,
            'training_executed':False,'model_execution':False,'production_eligible':False,'validation':{'accepted':False}}
        write(output/'results.json',result);return result
    subjects,adapters,original,inputs=admit(data,binding,output);bindings.update(inputs)
    protected={scenario for s in subjects if s['split'] in ('calibration','evaluation') for scenario in s.get('_source_scenarios',[])}
    held_tasks={s['task_key'] for s in subjects if s['split'] in ('calibration','evaluation')}
    held_families={s['family'] for s in subjects if s['split'] in ('calibration','evaluation')}
    if any(r['source'].get('scenario') in protected or r['source'].get('task_key') in held_tasks
           or (data['config']['requirements']['split_unit']=='family' and r['source'].get('family') in held_families) for r in original_replay):
        raise ValueError('original replay overlaps held-out study subjects')
    parent,_=export_model(output,'parent',parameters)
    evaluate=evaluator_factory(output/'measurements',adapters,parent)
    checkpoints={}
    def retain(identity,values,metadata):
        folder=output/'checkpoints'/identity;folder.mkdir(parents=True,exist_ok=False)
        artifact,_=export_model(folder,'parameters',values)
        write(folder/'manifest.json',{'artifact':artifact,'metadata':metadata,'production_eligible':False})
        checkpoints[identity]=artifact
    report=run_repair_stream(parameters,subjects,data['batches'],original_replay,binding,data['config'],policy,evaluate,retain,initial_replay=repair_replay)
    selected=None;validation={'accepted':False,'reason':'no feasible calibration candidate'}
    last=report['updates'][-1]
    if last['selection']['adaptive']['selected'] is not None:
        identity='adaptive/step-'+str(last['step']);selected=checkpoints[identity]
        validation=validate_locked(report['final'][identity],report['locked_calibration']['adaptive'],subjects,selected['parameter_bytes'],policy)
    verify_bindings(bindings)
    result={'schema':'alc-repair-session-results.v1','study':report,'selected':selected,'validation':validation,
        'original_observations':original,'input_bindings':bindings,'sources':sources,
        'training_executed':True,'model_execution':getattr(evaluate,'model_execution',True),'production_eligible':False,
        'output_bindings':{str(p.resolve()):digest(p) for p in output.rglob('*') if p.is_file() and 'sources' not in p.relative_to(output).parts}}
    write(output/'results.json',result)
    return result
