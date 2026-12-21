"""Research-only warm repair updates, shared replay and calibrated growth selection.

The evaluator is the existing host/native measurement seam. No model, task labels,
new runtime, production store or activation policy is implemented here.
"""
import copy
import numpy as np
from artifacts.learning_material import key
from evaluation.growth_selection import select_growth
from numerics.growth import grow_compact
from runtime.repair_learning import fit_learning_states,learning_target_errors
from runtime.repair_study import study_readiness,validate_schedule
from .replay import reservoir,sample


def stream_candidates(parameters,pairs,original_replay,binding,penalty,dimensions,max_bytes):
    if not dimensions or len(set(dimensions))!=len(dimensions) or any(type(n)is not int or n<0 for n in dimensions):
        raise ValueError('distinct explicit growth dimensions required')
    fixed,fit=fit_learning_states(parameters,pairs,original_replay,binding,penalty,'positive_state')
    results={'parent':{'parameters':{k:v.copy() for k,v in parameters.items()},'fit':None},'fixed':{'parameters':fixed,'fit':fit}}
    errors=learning_target_errors(parameters,pairs)
    for n in dimensions:
        if n==0:continue
        expanded,growth=grow_compact(parameters,errors,n,max_bytes)
        if not growth['added_dimensions']:continue
        updated,diagnostics=fit_learning_states(expanded,pairs,original_replay,binding,penalty,'positive_state')
        results['grow_'+str(n)]={'parameters':updated,'fit':diagnostics,'growth':growth}
    return results


def run_repair_stream(parameters,subjects,batches,original_replay,binding,config,policy,evaluate,retain_checkpoint,initial_replay=None):
    """Lock updates using calibration, then evaluate the complete frozen trajectory.

    evaluate receives parameter dictionaries, explicit subjects and phase, and
    returns observed behavioral receipts indexed by candidate ID. The checkpoint
    callback uses existing immutable artifact storage; this function never writes
    the production learner. Test evaluators remain model-free simulations.
    """
    readiness=study_readiness(subjects,config['requirements'])
    if not readiness['ready']:return {'readiness':readiness,'updates':[],'final':None,'evaluation_started':False}
    validate_schedule(subjects,batches,config.get("minimum_updates",2))
    if policy is None:raise ValueError('an explicit acceptance policy is required for adaptive updates')
    if (type(config['repair_replay_capacity'])is not int or config['repair_replay_capacity']<1
            or type(config['repair_replay_sample'])is not int or config['repair_replay_sample']<0):raise ValueError('invalid repair replay bounds')
    by_id={s['id']:s for s in subjects};calibration=[s for s in subjects if s['split'] in ('calibration','retention')]
    final=[s for s in subjects if s['split']=='evaluation']
    if not calibration or not final:raise ValueError('calibration and final evaluation required')
    rng=np.random.default_rng(config['seed']);memory=[];seen=0;history=[]
    if initial_replay is not None:
        memory=copy.deepcopy(initial_replay['observations']);seen=initial_replay['seen']
        if len(memory)>config['repair_replay_capacity'] or seen<len(memory):raise ValueError('invalid retained repair replay')
        rng.bit_generator.state=copy.deepcopy(initial_replay['rng_state'])
        # Revalidate typed replay before it can enter any update.
        if memory:
            held_tasks={s['task_key'] for s in subjects if s['split'] in ('calibration','evaluation')}
            held_families={s['family'] for s in subjects if s['split'] in ('calibration','evaluation')}
            if any(not p.get('_study_task') or p['_study_task'] in held_tasks or (config['requirements']['split_unit']=='family' and p.get('_study_family') in held_families) for p in memory):
                raise ValueError('repair replay overlaps held-out study subjects or lacks lineage')
            fit_learning_states(parameters,memory,[],binding,config['penalty'],'positive_state')
    locked_calibration={}
    branches={name:{k:v.copy() for k,v in parameters.items()} for name in ('fixed','adaptive')}
    acquired={b:set() for b in branches}
    checkpoints={'frozen':{k:v.copy() for k,v in parameters.items()}}
    def fingerprint(p):return key({k:{'shape':v.shape,'dtype':str(v.dtype),'values':v.tolist()} for k,v in p.items()})
    for step,ids in enumerate(batches,1):
        fresh=[{**copy.deepcopy(by_id[i]['pair']),'_study_task':by_id[i]['task_key'],'_study_family':by_id[i]['family']} for i in ids]
        fresh_scenarios={p['base_scenario'] for p in fresh}
        replay=sample([p for p in memory if p['base_scenario'] not in fresh_scenarios],config['repair_replay_sample'],rng)
        fitting=fresh+replay
        candidates={};branch_ids={};aliases={};fingerprints={}
        for branch,parent in branches.items():
            variants=stream_candidates(parent,fitting,original_replay,binding,config['penalty'],[0] if branch=='fixed' else config['growth_dimensions'],config['max_parameter_bytes'])
            branch_ids[branch]=[]
            for name,value in variants.items():
                identity=branch+'/'+name;branch_ids[branch].append(identity);candidates[identity]=value
                signature=fingerprint(value['parameters'])
                aliases[identity]=fingerprints.setdefault(signature,identity)
        unique={i:v['parameters'] for i,v in candidates.items() if aliases[i]==i}
        immutable={i:fingerprint(v) for i,v in unique.items()}
        measured=evaluate(unique,copy.deepcopy(calibration),'calibration')
        if set(measured)!=set(unique):raise ValueError('incomplete measured candidate coverage')
        if any(fingerprint(unique[i])!=sha for i,sha in immutable.items()):raise ValueError('measurement mutated candidate parameters')
        expected={s['id']:s['split'] for s in calibration}
        for rows in measured.values():
            for row in rows:
                if row['case_id'] not in expected or row['split']!=expected[row['case_id']] or row['cohort']!=('retention' if row['split']=='retention' else 'repair'):
                    raise ValueError('measurement cohort or partition changed')
        reports={}
        for branch,identities in branch_ids.items():
            sizes={i:sum(v.nbytes for v in candidates[i]['parameters'].values()) for i in identities}
            rows={i:copy.deepcopy(measured[aliases[i]]) for i in identities}
            selection=select_growth(sizes,rows,[s['id'] for s in calibration],policy)
            selected=selection['selected'];reports[branch]=selection
            locked_calibration[branch]=None if selected is None else copy.deepcopy(rows[selected])
            if selected is not None:branches[branch]={k:v.copy() for k,v in candidates[selected]['parameters'].items()}
            checkpoint=f'{branch}/step-{step}';checkpoints[checkpoint]={k:v.copy() for k,v in branches[branch].items()}
            locked=fingerprint(checkpoints[checkpoint])
            retain_checkpoint(checkpoint,checkpoints[checkpoint],{'step':step,'branch':branch,'selected':selected,'selection':selection})
            if fingerprint(checkpoints[checkpoint])!=locked:raise ValueError('checkpoint storage mutated parameters')
        diagnostic=None;forgetting={}
        if config.get('measure_seen_training',False):
            seen_ids=[i for group in batches[:step] for i in group]
            seen_subjects=[copy.deepcopy(by_id[i]) for i in seen_ids]
            locked={name:fingerprint(p) for name,p in branches.items()}
            diagnostic=evaluate(branches,seen_subjects,'training_diagnostic')
            if set(diagnostic)!=set(branches) or any(fingerprint(branches[name])!=sha for name,sha in locked.items()):raise ValueError('invalid/mutating training diagnostic')
            for branch,rows in diagnostic.items():
                if {r['case_id'] for r in rows}!=set(seen_ids) or any(r['split']!='train' or type(r['known'])is not bool or type(r['passed'])is not bool for r in rows):raise ValueError('training diagnostic coverage differs')
                forgetting[branch]={'previously_verified':len(acquired[branch]),
                    'lost_known':sum(r['case_id'] in acquired[branch] and r['known'] and not r['passed'] for r in rows),
                    'unknown':sum(r['case_id'] in acquired[branch] and not r['known'] for r in rows),
                    'seen_repairs':len(rows),'currently_passed':sum(r['known'] and r['passed'] for r in rows)}
                acquired[branch].update(r['case_id'] for r in rows if r['known'] and r['passed'])
        memory=[p for p in memory if p['base_scenario'] not in fresh_scenarios]
        memory,seen=reservoir(memory,seen,fresh,config['repair_replay_capacity'],rng)
        history.append({'step':step,'fresh_ids':ids,'repair_replay_count':len(replay),'selection':reports,'training_diagnostic':diagnostic,'acquired_repair_retention':forgetting,
            'candidates':{i:{'parameter_fingerprint':fingerprint(v['parameters']),'parameter_bytes':sum(a.nbytes for a in v['parameters'].values()),
                'fit':v['fit'],'growth':v.get('growth'),'measurement_alias':aliases[i]} for i,v in candidates.items()}})
    # All choices are locked before any final subject is handed to the evaluator.
    locked={i:fingerprint(p) for i,p in checkpoints.items()}
    final_report=evaluate(checkpoints,copy.deepcopy(final),'evaluation')
    if any(fingerprint(checkpoints[i])!=sha for i,sha in locked.items()):raise ValueError('final measurement mutated checkpoint')
    if set(final_report)!=set(checkpoints):raise ValueError('final trajectory coverage differs')
    for rows in final_report.values():
        if {r['case_id'] for r in rows}!={s['id'] for s in final} or any(r['split']!='evaluation' for r in rows):raise ValueError('final subject coverage differs')
    return {'readiness':readiness,'updates':history,'final':final_report,'checkpoints':list(checkpoints),
        'evaluation_started':True,'repair_replay_seen':seen,'production_eligible':False,
        'locked_calibration':locked_calibration,
        'repair_replay':{'observations':memory,'seen':seen,'rng_state':copy.deepcopy(rng.bit_generator.state)}}
