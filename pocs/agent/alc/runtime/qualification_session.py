"""Restartable source decisions and bounded frozen verification, using import artifacts."""
from collections import Counter
import json
from pathlib import Path
import shutil
import subprocess
import uuid
from artifacts.learning_material import key
from artifacts.material_refresh import load_import
from artifacts.provenance import digest, write, snapshot_sources
from artifacts.sideband_store import atomic_json
from learning.sideband import normalize_observation
from runtime.material_collection import collection_lock, storage_bytes
from runtime.material_sources import json_object, read_bytes
from runtime.material_qualification import MODEL_FIELDS, candidate_key, qualify, request_for, verification_key
from runtime.qualification_reference import cases_for, execute, execution_identity, verify_run
from runtime.reference_learning import observations_from_capture


def configuration(path):
    path = Path(path).resolve(); value = json_object(read_bytes(path, 65536))
    allowed = {'schema', 'output_root', 'model_identity', 'binding', 'execution', 'cached_runs', 'reference_captures',
               'source_classes', 'source_classes_path', 'max_fresh_per_tick', 'max_records', 'max_bytes', 'max_storage_bytes', 'max_reports'}
    if value.get('schema') != 'alc-qualification-config.v1' or set(value) - allowed:
        raise ValueError('unsupported qualification configuration')
    def location(text):
        if not isinstance(text, str) or not text: raise ValueError('explicit qualification path required')
        return str((path.parent / text).resolve())
    value['output_root'] = location(value['output_root'])
    identity = value['model_identity']; binding = value['binding']
    if set(identity) != set(MODEL_FIELDS) or any(not isinstance(v,str) or not v for v in identity.values()):
        raise ValueError('complete execution model identity required')
    if (set(binding) != {'model_sha256','architecture','layer','operation','width'} or binding['operation'] != 'ffn_residual'
            or type(binding['layer']) is not int or binding['layer'] < 0 or type(binding['width']) is not int or binding['width'] < 1
            or not binding['model_sha256'] or not binding['architecture']): raise ValueError('invalid qualification binding')
    for name, default in {'max_fresh_per_tick':0,'max_records':10000,'max_bytes':64*1024*1024,
                          'max_storage_bytes':512*1024*1024,'max_reports':64}.items():
        value.setdefault(name,default)
        if type(value[name]) is not int or value[name] < (0 if name=='max_fresh_per_tick' else 1): raise ValueError('invalid qualification bound')
    value['cached_runs'] = [location(p) for p in value.get('cached_runs', [])]
    value['reference_captures'] = [location(p) for p in value.get('reference_captures', [])]
    value.setdefault('source_classes', {})
    if any(v not in ('unknown','natural_observation','controlled_experiment') for v in value['source_classes'].values()):
        raise ValueError('invalid source classification attestation')
    if value.get('source_classes_path'): value['source_classes_path']=location(value['source_classes_path'])
    execution = value.get('execution')
    if execution is not None:
        fields = {'model','observer','functional','oracle','gpu_layers','cache_type','context_size','max_prompt_tokens','response_tokens','timeout_seconds'}
        if set(execution) != fields: raise ValueError('complete frozen verification execution configuration required')
        for name in ('model','observer','functional','oracle'): execution[name] = location(execution[name])
        if execution['cache_type'] not in ('f16','f32') or not isinstance(execution['gpu_layers'],str): raise ValueError('invalid verification precision/backend')
        for name, maximum in (('context_size',32768),('max_prompt_tokens',4096),('response_tokens',256),('timeout_seconds',3600)):
            if type(execution[name]) is not int or not 1<=execution[name]<=maximum: raise ValueError('invalid verification execution bound')
    if value['max_fresh_per_tick'] and execution is None: raise ValueError('fresh verification requires configured execution')
    return value


def supported_oracle(request, execution, folder):
    if request.get("route") == "reference_imitation": return True
    import subprocess
    source=folder/'oracle-capability-input.json'; target=folder/'oracle-capability-output.json'
    write(source,[{'scenario':'capability','verifier':request['verifier'],'parser_valid':False,'tool_call':None}])
    with (folder/'oracle-capability.log').open('w') as log:
        subprocess.run([execution['oracle'],str(source),str(target)],check=True,timeout=execution['timeout_seconds'],stdout=log,stderr=log)
    results=json.loads(target.read_text())
    return len(results)==1 and results[0].get('known') is True


def reference_decisions(config, automatic=()):
    result=[]
    for capture in sorted(set([*config['reference_captures'],*automatic])):
        origin={}
        manifest=Path(capture).parent/'verification.json'
        if capture in automatic and manifest.is_file():
            cached=json.loads(manifest.read_text());origin=cached.get('origin',{})
        for split in ('train','discovery','calibration','validation','evaluation'):
            # Select recorded partitions; never relabel held-out captures as train.
            from artifacts.captures import read_reference_capture
            reference=read_reference_capture(Path(capture),config['binding']['layer'],config['binding']['model_sha256'],fresh=True)
            if not any(r['row']['split']==split for r in reference.records.values()): continue
            binding, rows=observations_from_capture(Path(capture),config['binding']['layer'],model_sha256=config['binding']['model_sha256'],split=split)
            if binding!=config['binding']: raise ValueError('reference capture/model boundary mismatch')
            for row in rows:
                normalize_observation(row,binding)
                result.append({'schema':'alc-source-qualification.v1','candidate_key':key(row),'route':'original_reference',
                    'status':'approved','reasons':['original_reference_verified'],'source_capture':capture,
                    'source':row['source'],'producer_split':origin.get('producer_split','unknown') if capture in automatic else split,
                    'capture_split':split,'source_origin':origin,'binding':binding,'training_ready':False,
                    'task_key':origin.get('task_key'),'family':origin.get('family'),'scope':origin.get('scope'),
                    'source_class':config.get('source_classes',{}).get(key(row),origin.get('source_class','unknown')),
                    'remaining':['explicit_study_partition',*(['producer_partition_lineage'] if capture in automatic and not origin.get('producer_split') else [])],
                    'production_eligible':False})
    return result


def failure_detail(stage, error):
    tails={}
    for name in ('oracle-capability.log','capture/disabled.log','capture/observed.log','native/runtime.log'):
        path=stage/name
        if path.is_file() and not path.is_symlink() and path.resolve().is_relative_to(stage.resolve()):
            with path.open('rb') as stream:
                stream.seek(max(0,path.stat().st_size-4096));tails[name]=stream.read(4096).decode(errors='replace')
    return {'exception':type(error).__name__,'detail':str(error)[:4096],'log_tails':tails}


def run(material, config_path):
    config=configuration(config_path); material=Path(material).resolve(); root=Path(config['output_root'])
    if root==material or root in material.parents or material in root.parents: raise ValueError('qualification output must be separate from input material')
    root.mkdir(parents=True,exist_ok=True)
    with collection_lock(root):
        rows, material_receipt=load_import(material,config['max_records'],config['max_bytes'])
        if len(rows)>config['max_records']: raise ValueError('qualification record budget exceeded')
        state_path=root/'STATE.json'; state=json_object(read_bytes(state_path,65536)) if state_path.exists() else {}
        model_key=key({'model_identity':config['model_identity'],'binding':config['binding']})
        if state and (state.get('schema')!='alc-qualification-state.v1' or
                (state.get('model_binding_sha256')!=model_key if 'model_binding_sha256' in state else state.get('config_sha256')!=key(config))):
            raise ValueError('qualification model binding changed; explicit migration/new root required')
        if state:
            import re
            current=state.get('current','')
            if not re.fullmatch(r'q-[0-9a-f]{64}',current) or digest(root/current/'manifest.json')!=state['manifest_sha256']:
                raise ValueError('qualification state/manifest changed')
        for abandoned in root.glob('.stage-*'):
            if abandoned.is_symlink(): raise ValueError('qualification staging symlink')
            if abandoned.is_dir(): shutil.rmtree(abandoned)
        classes={candidate_key(row):row.get('source_class','unknown') for row in rows}
        classes.update(config['source_classes']);attestation=None
        if config.get('source_classes_path'):
            path=Path(config['source_classes_path'])
            additions=json_object(read_bytes(path,config['max_bytes']))
            if any(v not in ('unknown','natural_observation','controlled_experiment') for v in additions.values()):
                raise ValueError('invalid source classification attestation')
            classes.update(additions);attestation={'path':str(path),'sha256':digest(path)}
        execution=config.get('execution'); epoch=execution_identity(execution) if execution else None
        decisions=[]; requests=[]; eligible=[]; errors=[]; evidence_by_key={}; reused=0; reference_captures=set()
        for row in sorted(rows,key=candidate_key):
            decision=qualify(row,config['model_identity'],config['binding'],source_class=classes.get(candidate_key(row),'unknown'))
            request=request_for(row,config['model_identity'],config['binding'])
            request['source_class']=classes.get(candidate_key(row),'unknown')
            if decision['reasons']==['bound_verification_missing']:
                try:
                    cases_for(request)
                    cache_key=key({'verification_key':verification_key(request),'execution':epoch})
                    folders=[root/'runs'/cache_key,*map(Path,config['cached_runs'])]
                    for folder in folders:
                        if not (folder/'verification.json').is_file(): continue
                        cached_manifest=json.loads((folder/'verification.json').read_text())
                        if cached_manifest.get('verification_key')!=verification_key(request): continue
                        if execution is None: break
                        if cached_manifest.get('execution_identity') is not None and cached_manifest['execution_identity']!=epoch: continue
                        evidence=verify_run(folder,request,execution)
                        evidence_by_key[request['candidate_key']]=evidence
                        decision=qualify(row,config['model_identity'],config['binding'],evidence,
                            source_class=classes.get(candidate_key(row),'unknown'))
                        decision['verification_manifest']={'path':str(folder/'verification.json'),'sha256':digest(folder/'verification.json')}
                        if (folder/'capture/provenance.json').is_file():reference_captures.add(str(folder/'capture'))
                        reused+=1; break
                    else:
                        eligible.append((row,request,cache_key))
                    if request['candidate_key'] not in evidence_by_key and not any(e[1]['candidate_key']==request['candidate_key'] for e in eligible):
                        eligible.append((row,request,cache_key))
                except (ValueError,OSError,subprocess.SubprocessError) as error:
                    decision.update(status='pending',reasons=['verification_unavailable',str(error)])
            decisions.append(decision)
        fresh=0; attempts=0; cursor=state.get('cursor','')
        ordered=sorted(eligible,key=lambda item:(item[1]['candidate_key']<=cursor,item[1]['candidate_key']))
        for row,request,cache_key in ordered:
            if attempts>=config['max_fresh_per_tick']: break
            attempts+=1
            cursor=request['candidate_key']; stage=root/('.stage-'+uuid.uuid4().hex)
            try:
                existing=root/'runs'/cache_key
                if (existing/'verification.json').is_file():
                    cached=verify_run(existing,request,execution)
                    decision=qualify(row,config['model_identity'],config['binding'],cached,
                        source_class=classes.get(candidate_key(row),'unknown'))
                    decision['verification_manifest']={'path':str(existing/'verification.json'),'sha256':digest(existing/'verification.json')}
                    decisions=[decision if d['candidate_key']==cursor else d for d in decisions]
                    if (existing/'capture/provenance.json').is_file():reference_captures.add(str(existing/'capture'))
                    reused+=1;continue
                stage.mkdir()
                if not supported_oracle(request,execution,stage):
                    errors.append({'candidate_key':cursor,'reason':'semantic_verifier_unsupported'});continue
                shutil.rmtree(stage)
                evidence=execute(stage,request,execution)
                fresh+=1
                if storage_bytes(root)>config['max_storage_bytes']: raise ValueError('qualification storage budget exceeded')
                folder=root/'runs'/cache_key;folder.parent.mkdir(exist_ok=True)
                if folder.exists(): raise ValueError('verification cache conflict; retained for inspection')
                stage.rename(folder)
                if (folder/'capture/provenance.json').is_file():reference_captures.add(str(folder/'capture'))
                decision=qualify(row,config['model_identity'],config['binding'],evidence,
                    source_class=classes.get(candidate_key(row),'unknown'))
                decision['verification_manifest']={'path':str(folder/'verification.json'),'sha256':digest(folder/'verification.json')}
                decisions=[decision if d['candidate_key']==cursor else d for d in decisions]
            except (ValueError,OSError,RuntimeError,subprocess.SubprocessError) as error:
                errors.append({'candidate_key':cursor,'reason':'fresh_verification_failed',**failure_detail(stage,error)})
            finally:
                if stage.exists():shutil.rmtree(stage)
        decisions.extend(reference_decisions({**config,'source_classes':classes},reference_captures))
        by_key={error['candidate_key']:error for error in errors}
        for decision in decisions:
            if decision['candidate_key'] in by_key:
                decision.update(status='pending',reasons=[by_key[decision['candidate_key']]['reason']],
                                verification_error=by_key[decision['candidate_key']])
            decision['decision_key']=key({k:v for k,v in decision.items() if k!='decision_key'})
            if decision['status']=='pending': requests.append({'candidate_key':decision['candidate_key'],'route':decision['route'],'reasons':decision['reasons']})
        if len(decisions)>config['max_records']: raise ValueError('combined qualification record budget exceeded')
        counts=dict(Counter(d['status'] for d in decisions)); routes=dict(Counter(d['route'] for d in decisions))
        batch_key=key({'decisions':decisions,'material_sha256':material_receipt['material_sha256'],'config':config})
        destination=root/('q-'+batch_key)
        if state.get('current')!=destination.name:
            if not destination.exists() and len(list(root.glob('q-*')))>=config['max_reports']: raise ValueError('qualification report history budget exceeded')
            stage=root/('.stage-'+uuid.uuid4().hex);stage.mkdir()
            try:
                content=''.join(json.dumps(d,allow_nan=False)+'\n' for d in decisions)
                if len(content.encode())>config['max_bytes']: raise ValueError('qualification output byte budget exceeded')
                (stage/'decisions.jsonl').write_text(content);write(stage/'verification-requests.json',requests)
                write(stage/'source-classes.json',classes)
                write(stage/'manifest.json',{'schema':'alc-qualification-batch.v1','config_sha256':key(config),
                    'material_receipt':material_receipt,'decisions_sha256':digest(stage/'decisions.jsonl'),
                    'requests_sha256':digest(stage/'verification-requests.json'),'counts':counts,'routes':routes,
                    'source_class_attestation':attestation,'source_classes_sha256':digest(stage/'source-classes.json'),'verification_errors':errors,
                    'sources':snapshot_sources(stage),'training_executed':False,'production_eligible':False})
                if storage_bytes(root)>config['max_storage_bytes']: raise ValueError('qualification storage budget exceeded')
                if destination.exists():
                    if (destination/'decisions.jsonl').read_text()!=content: raise ValueError('qualification artifact conflict')
                else:stage.rename(destination)
            finally:
                if stage.exists():shutil.rmtree(stage)
        manifest=json_object(read_bytes(destination/'manifest.json',config['max_bytes']))
        if digest(destination/'decisions.jsonl')!=manifest['decisions_sha256'] or digest(destination/'verification-requests.json')!=manifest['requests_sha256']:
            raise ValueError('qualification artifact changed')
        if attestation and digest(Path(attestation['path']))!=attestation['sha256']:
            raise ValueError('source classification changed during qualification')
        if 'source_classes_sha256' in manifest and digest(destination/'source-classes.json')!=manifest['source_classes_sha256']:
            raise ValueError('qualification source classifications changed')
        atomic_json(state_path,{'schema':'alc-qualification-state.v1','config_sha256':key(config),'current':destination.name,
                    'manifest_sha256':digest(destination/'manifest.json'),'model_binding_sha256':model_key,'cursor':cursor})
        return {'current':str(destination),'counts':counts,'routes':routes,'fresh_verifications':fresh,
                'reused_verifications':reused,'verification_attempts':attempts,'training_executed':False,'errors':errors}
