"""Qualified sources to immutable typed study jobs; no model execution or relabeling."""
import json
from typing import Any
from pathlib import Path
from artifacts.learning_material import key
from artifacts.provenance import digest,write,verify_bindings
from artifacts.sideband_store import atomic_json
from runtime.material_collection import collection_lock,storage_bytes
from runtime.material_sources import json_object,read_bytes
from runtime.repair_study import study_readiness,validate_schedule
from runtime.repair_session import load_job

SPLITS=('train','calibration','evaluation','retention')


def configuration(path):
    path=Path(path).resolve();value=json_object(read_bytes(path,65536))
    required={'schema','output_root','study_config','seed','split_weights','batch_size','max_subjects','max_jobs','max_bytes','max_storage_bytes'}
    if set(value)!=required or value['schema']!='alc-study-inputs.v1':raise ValueError('unsupported study-input configuration')
    for name in ('output_root','study_config'):value[name]=str((path.parent/value[name]).resolve())
    if type(value['seed'])is not int or value['seed']<0 or set(value['split_weights'])!=set(SPLITS):raise ValueError('explicit split weights required')
    if any(type(n)is not int or n<1 for n in value['split_weights'].values()):raise ValueError('split weights must be positive integers')
    for name,maximum in (('batch_size',128),('max_subjects',128),('max_jobs',64),('max_bytes',64*1024**2),('max_storage_bytes',4*1024**3)):
        if type(value[name])is not int or not 1<=value[name]<=maximum:raise ValueError('invalid study-input budget')
    return value


def assigned_partition(decision,config,unit):
    producer=decision['producer_split']
    if producer in (*SPLITS,'discovery'):return producer
    if producer!='unassigned':raise ValueError('unknown producer partition')
    # Membership is independent of task answers, candidate quality and arrival order.
    offset=int(key({'seed':config['seed'],'unit':unit}),16)%sum(config['split_weights'].values())
    for split in SPLITS:
        offset-=config['split_weights'][split]
        if offset<0:return split
    raise AssertionError('unreachable partition')


def build(batch,config_path):
    config=configuration(config_path);batch=Path(batch).resolve();root=Path(config['output_root'])
    study=json_object(read_bytes(config['study_config'],65536))
    root.mkdir(parents=True,exist_ok=True)
    with collection_lock(root):
        manifest=json_object(read_bytes(batch/'manifest.json',config['max_bytes']))
        if digest(batch/'decisions.jsonl')!=manifest['decisions_sha256']:raise ValueError('qualification decisions changed')
        data=read_bytes(batch/'decisions.jsonl',config['max_bytes'])
        decisions=[json_object(line) for line in data.splitlines() if line.strip()]
        if len(decisions)>10000:raise ValueError('decision count exceeds budget')
        state_path=root/'STATE.json'
        state: dict[str, Any]=json_object(read_bytes(state_path,config['max_bytes'])) if state_path.exists() else {
            'schema':'alc-study-input-state.v1','jobs':[],'reserved_tasks':[],'reserved_units':[]}
        if state['schema']!='alc-study-input-state.v1':raise ValueError('unsupported study-input state')
        if state.get('current_report'):verify_bindings({state['current_report']:state['report_sha256']})
        partition_binding=key({k:config[k] for k in ('seed','split_weights') }|{'split_unit':study['requirements']['split_unit']})
        if state.get('partition_binding',partition_binding)!=partition_binding:raise ValueError('partition policy changed; explicit new root required')
        state['partition_binding']=partition_binding
        bindings_seen={key(d['binding']) for d in decisions if d.get('binding')}
        if len(bindings_seen)>1:raise ValueError('qualification batch crosses model/boundary')
        if bindings_seen:
            model_binding=next(iter(bindings_seen))
            if state.get('model_binding',model_binding)!=model_binding:raise ValueError('study model binding changed; explicit new root required')
            state['model_binding']=model_binding
        for job in state['jobs']:verify_bindings({job['path']:job['sha256']})
        reserved: set[str]=set(state['reserved_tasks']);reserved_units: set[str]=set(state['reserved_units'])
        subjects: list[dict[str,Any]]=[]
        excluded=[];reference_inputs=[];bindings={}
        bindings[str(batch/'manifest.json')]=digest(batch/'manifest.json');bindings[str(batch/'decisions.jsonl')]=manifest['decisions_sha256']
        bindings[config['study_config']]=digest(config['study_config']);bindings[str(Path(config_path).resolve())]=digest(config_path)
        seen={};units={};model=None
        for decision in sorted(decisions,key=lambda d:(d.get('route')!='repair',d['candidate_key'])):
            identity=decision['candidate_key']
            def exclude(reason):excluded.append({'candidate_key':identity,'reason':reason})
            if decision['status']!='approved':exclude('source_not_qualified');continue
            if decision['route']=='original_reference':
                reference_inputs.append({'candidate_key':identity,'source_capture':decision['source_capture'],
                    'producer_split':decision['producer_split'],'binding':decision['binding'],'source':decision['source']})
                continue
            if decision['route'] not in ('repair','positive'):exclude('typed_source_adapter_required');continue
            task=decision.get('task_key');family=decision.get('family')
            if not isinstance(task,str) or not task or not isinstance(family,str) or not family:exclude('explicit_task_family_required');continue
            unit=family if study['requirements']['split_unit']=='family' else task
            try:split=assigned_partition(decision,config,unit)
            except ValueError:exclude('producer_partition_lineage_required');continue
            if split!='retention' and (task in reserved or unit in reserved_units):exclude('already_reserved_for_study');continue
            if study['requirements']['require_natural'] and split in ('train','calibration','evaluation') and decision['source_class']!='natural_observation':
                exclude('natural_source_required');continue
            if task in seen:
                if seen[task]!=(split,family):raise ValueError('qualified task crosses partitions/families')
                exclude('duplicate_underlying_task');continue
            if unit in units and units[unit]!=split:raise ValueError('partition unit crosses producer partitions')
            verification=decision.get('verification_manifest')
            if not verification:exclude('bound_native_run_required');continue
            path=Path(verification['path']).resolve()
            if digest(path)!=verification['sha256']:raise ValueError('native proof receipt changed')
            request=path.parent/'request.json';bindings[str(path)]=verification['sha256'];bindings[str(request)]=digest(request)
            if model is not None and decision['binding']!=model:raise ValueError('study crosses model/boundary')
            model=decision['binding'];seen[task]=(split,family);units[unit]=split
            subjects.append({'id':'subject-'+key(task),'task_key':task,'family':family,'split':split,'source_class':decision['source_class'],
                'source_refs':[decision['source_ref']],'route':decision['route'],'qualification_run':str(path.parent),
                'qualification_decision':{'batch':str(batch),'candidate_key':identity,'decision_key':decision['decision_key']}})
        if len(subjects)>config['max_subjects']:raise ValueError('qualified study subject budget exceeded')
        ready=study_readiness(subjects,study['requirements'])
        training=[s['id'] for s in subjects if s['split']=='train'];size=config['batch_size']
        batches=[training[i:i+size] for i in range(0,len(training),size)]
        reasons=list(ready['reasons'])
        if ready['ready']:
            try:validate_schedule(subjects,batches,study['minimum_updates'])
            except ValueError as error:reasons.append(str(error))
        job=None
        if not reasons:
            if len(state['jobs'])>=config['max_jobs']:raise ValueError('study job history budget exceeded')
            payload={'schema':'alc-repair-session.v1','subjects':subjects,'batches':batches,'config':study,'input_bindings':bindings}
            job_key=key(payload);folder=root/('job-'+job_key);folder.mkdir(exist_ok=True)
            job_path=folder/'job.json'
            if job_path.exists():
                if json.loads(job_path.read_text())!=payload:raise ValueError('study job conflict')
            else:write(job_path,payload)
            load_job(job_path)
            job={'path':str(job_path),'sha256':digest(job_path)}
            if job not in state['jobs']:state['jobs'].append(job)
            state['reserved_tasks']=sorted(reserved|{s['task_key'] for s in subjects if s['split']!='retention'})
            state['reserved_units']=sorted(reserved_units|{s['family'] if study['requirements']['split_unit']=='family' else s['task_key'] for s in subjects if s['split']!='retention'})
        report={'schema':'alc-study-input-report.v1','qualification_batch':str(batch),'subjects':subjects,'readiness':ready,
            'ready':not reasons,'blocking_reasons':reasons,'excluded':excluded,'original_reference_inputs':reference_inputs,
            'job':job,'model_execution':False,'training_executed':False,'production_eligible':False,
            'partitioning':'producer partitions first; unassigned uses stable task/family hash; no namespace or answer routing'}
        report_key=key(report);report_path=root/('report-'+report_key+'.json')
        if not report_path.exists():write(report_path,report)
        elif json.loads(report_path.read_text())!=report:raise ValueError('study report conflict')
        state.update(current_report=str(report_path),report_sha256=digest(report_path))
        if storage_bytes(root)>config['max_storage_bytes']:raise ValueError('study-input storage budget exceeded')
        atomic_json(state_path,state)
        return {'current_report':str(report_path),'ready':report['ready'],'job':job,'jobs':state['jobs'],'blocking_reasons':reasons}
