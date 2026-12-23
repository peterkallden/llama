"""Bounded background study/validation/publication on the existing sideband store."""
import json
import os
import re
from pathlib import Path
import signal
import subprocess
import sys
from typing import Any
from artifacts.learning_material import key
from artifacts.predictors import load_predictor
from artifacts.provenance import digest,verify_bindings,verify_sources
from artifacts.sideband_store import atomic_json
from learning.sideband import ContinualSideband
from runtime.material_collection import collection_lock,storage_bytes
from runtime.repair_session import load_job


def configuration(path):
    path=Path(path).resolve();value=json.loads(path.read_text())
    fields={'schema','store','jobs','automatic_publication','max_jobs_per_tick','max_jobs','max_storage_bytes','study_timeout_seconds'}
    if set(value)-{'jobs_root','reference_qualification'}!=fields or value['schema']!='alc-learning-cycle.v1' or type(value['automatic_publication'])is not bool:
        raise ValueError('unsupported learning cycle configuration')
    for name,maximum in (('max_jobs_per_tick',4),('max_jobs',256),('max_storage_bytes',16*1024**3),('study_timeout_seconds',86400)):
        if type(value[name])is not int or not 1<=value[name]<=maximum:raise ValueError('invalid learning cycle budget')
    if not isinstance(value['jobs'],list) or len(value['jobs'])>value['max_jobs']:raise ValueError('job budget exceeded')
    if value.get('jobs_root'):
        root=(path.parent/value['jobs_root']).resolve()
        if (root/'STATE.json').exists():
            jobs=json.loads((root/'STATE.json').read_text())
            if jobs.get('schema')!='alc-study-input-state.v1':raise ValueError('invalid generated study jobs')
            for job in jobs['jobs']:verify_bindings({job['path']:job['sha256']})
            value['jobs'].extend(job['path'] for job in jobs['jobs'])
            if len(value['jobs'])>value['max_jobs']:raise ValueError('generated job budget exceeded')
    if value.get('reference_qualification'): value['reference_qualification']=str((path.parent/value['reference_qualification']).resolve())
    value['store']=str((path.parent/value['store']).resolve())
    value['jobs']=[str((path.parent/p).resolve()) for p in value['jobs']]
    if len(set(value['jobs']))!=len(value['jobs']):raise ValueError('duplicate study job')
    return value


def execute(job,output,store,parent,timeout):
    """Stop the entire owned process group on timeout, including native children."""
    command=[sys.executable,str(Path(__file__).parents[1]/'run_repair_session.py'),str(job),str(output),'--store',str(store),'--parent',parent]
    with (output.parent/(output.name+'.log')).open('w') as log:
        process=subprocess.Popen(command,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
        try:
            if process.wait(timeout=timeout):raise RuntimeError('repair study failed; see retained study log')
        except BaseException:
            if process.poll() is None:os.killpg(process.pid,signal.SIGKILL);process.wait()
            raise


def checked_result(output):
    result=json.loads((output/'results.json').read_text())
    if result.get('schema')!='alc-repair-session-results.v1':raise ValueError('invalid study result')
    if result.get('training_executed'):
        verify_bindings(result['input_bindings']);verify_bindings(result['output_bindings']);verify_sources(result['sources'],output/'sources')
        load_predictor(result['selected']) if result.get('selected') else None
    return result


def tick(config_path,runner=execute):
    config=configuration(config_path);config_sha=digest(config_path);learner=ContinualSideband(config['store'])
    # This is the existing store, not a second learner/database or inference runtime.
    root=learner.store.root/'learning';root.mkdir(exist_ok=True)
    with collection_lock(root):
        state_path=root/'STATE.json'
        state: dict[str, Any]=json.loads(state_path.read_text()) if state_path.exists() else {'schema':'alc-learning-cycle-state.v1','jobs':{}}
        if state.get('schema')!='alc-learning-cycle-state.v1':raise ValueError('invalid learning cycle state')
        attempts=0
        for job_path in config['jobs']:
            job=Path(job_path);identity=key({'path':str(job),'sha256':digest(job)})
            record=state['jobs'].get(identity)
            if record and record['status'] in ('published','rejected','blocked','failed','stale'):continue
            if record is None:
                if attempts>=config['max_jobs_per_tick']:break
                if len(state['jobs'])>=config['max_jobs'] or storage_bytes(root)>=config['max_storage_bytes']:raise ValueError('learning history budget exceeded')
                _,_,ready=load_job(job)
                parent=learner.status()['current'];record={'job':str(job),'job_sha256':digest(job),'parent':parent,'status':'running'}
                state['jobs'][identity]=record;atomic_json(state_path,state)
                if not ready['ready']:
                    record.update(status='blocked',reasons=ready['reasons']);atomic_json(state_path,state);continue
                attempts+=1
                try:runner(job,root/identity,learner.store.root,parent,config['study_timeout_seconds'])
                except (ValueError,OSError,RuntimeError,subprocess.SubprocessError) as error:
                    record.update(status='failed',reason=str(error)[:4096]);atomic_json(state_path,state);continue
            output=root/identity
            try:
                if digest(job)!=record['job_sha256'] or digest(config_path)!=config_sha:raise ValueError('learning inputs changed during tick')
                if storage_bytes(root)>config['max_storage_bytes']:raise ValueError('learning storage budget exceeded')
                result=checked_result(output)
                receipt=digest(output/'results.json')
                if record.get('result_sha256',receipt)!=receipt:raise ValueError('completed study result changed')
                record['result_sha256']=receipt
                if not result['validation']['accepted'] or not result.get('selected'):
                    record.update(status='rejected',validation=result['validation']);atomic_json(state_path,state);continue
                # Recover a candidate staged immediately before an interrupted tick.
                if not record.get('version'):
                    with learner.store.locked():
                        current=learner.store.state()
                        versions=[]
                        for name in current['versions']:
                            _,manifest,_=learner._version(current,name)
                            if manifest['diagnostics'].get('validation',{}).get('receipt_sha256')==receipt:versions.append(name)
                    if len(versions)>1:raise ValueError('ambiguous prepared study version')
                    if versions:record['version']=versions[0]
                    else:
                        if learner.status()['current']!=record['parent']:
                            record.update(status='stale');atomic_json(state_path,state);continue
                        data,_,_=load_job(job)
                        change=result.get('representation_change')
                        prepare=learner.prepare_consolidated if change is not None else learner.prepare_validated
                        extra={'consolidation':change} if change is not None else {}
                        record['version']=prepare(load_predictor(result['selected']),expected_parent=record['parent'],
                            max_parameter_bytes=data['config']['max_parameter_bytes'],
                            validation={**result['validation'],'receipt_sha256':receipt},
                            repair_replay=result['study']['repair_replay'],original_observations=result['original_observations'],**extra)
                    record['status']='prepared';atomic_json(state_path,state)
                if config['automatic_publication']:
                    learner.publish(record['version']);record['status']='published';atomic_json(state_path,state)
            except (ValueError,OSError,RuntimeError) as error:
                record.update(status='failed',reason=str(error)[:4096]);atomic_json(state_path,state)
        reference_result = None
        if config.get('reference_qualification'):
            if storage_bytes(root)>config['max_storage_bytes']: raise ValueError('learning history budget exceeded')
            from runtime.reference_learning import prepare_qualified_references
            qualification = Path(config['reference_qualification'])
            if (qualification/'STATE.json').is_file():
                checkpoint = json.loads((qualification/'STATE.json').read_text())
                if checkpoint.get('schema')!='alc-qualification-state.v1' or not re.fullmatch(r'q-[0-9a-f]{64}',checkpoint.get('current','')):
                    raise ValueError('invalid qualification checkpoint')
                batch = qualification/checkpoint['current']
                if digest(batch/'manifest.json') != checkpoint['manifest_sha256']: raise ValueError('qualification checkpoint changed')
            else: batch = qualification
            identity = digest(batch/'manifest.json')
            history = state.setdefault('reference_batches',{})
            if identity in history: reference_result = history[identity]
            else:
                if len(history)>=config['max_jobs']: raise ValueError('reference training history budget exceeded')
                reference_result = prepare_qualified_references(learner,batch)
                history[identity] = reference_result
                atomic_json(state_path,state)
        return {'jobs':state['jobs'],'studies_started':attempts,'current':learner.status()['current'],
            'reference_learning':reference_result,'automatic_publication':config['automatic_publication'],'production_inference_enabled':False}
