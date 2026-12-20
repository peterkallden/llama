"""Explicit task/family partitions and readiness, separate from learning admission."""
from collections import Counter

PARTITIONS=('discovery','train','calibration','evaluation','retention')


def study_readiness(subjects, requirements):
    if type(requirements.get('require_natural'))is not bool or not {'train','calibration','evaluation','retention'}<=set(requirements['minimum_tasks']):
        raise ValueError('explicit natural scope and train/calibration/evaluation/retention minima required')
    if any(requirements['minimum_tasks'][s]<1 for s in ('train','calibration','evaluation','retention')):
        raise ValueError('study cohort minima must be positive')
    seen=set();tasks={};families={};counts=Counter();natural=Counter();task_sets={s:set() for s in PARTITIONS};natural_tasks={s:set() for s in PARTITIONS};family_sets={s:set() for s in PARTITIONS}
    for row in subjects:
        identity=row['id'];split=row['split'];task=row['task_key'];family=row['family']
        if any(not isinstance(v,str) or not v for v in (identity,task,family)) or identity in seen or split not in PARTITIONS:raise ValueError('invalid or duplicate study subject')
        if row.get('source_class') not in ('natural_observation','controlled_experiment','unknown'):raise ValueError('explicit source classification required')
        if not isinstance(row.get('source_refs'),list) or not row['source_refs'] or any(not isinstance(v,str) or not v for v in row['source_refs']):raise ValueError('source lineage required')
        seen.add(identity)
        if task in tasks and tasks[task]!=split:raise ValueError('underlying task crosses partitions')
        tasks[task]=split
        if requirements['split_unit']=='family' and family in families and families[family]!=split:
            raise ValueError('semantic family crosses partitions')
        families[family]=split;counts[split]+=1;family_sets[split].add(family);task_sets[split].add(task)
        if row['source_class']=='natural_observation':natural[split]+=1;natural_tasks[split].add(task)
    if requirements['split_unit'] not in ('task','family'):raise ValueError('split unit must be task or family')
    reasons=[]
    if requirements['require_natural']:
        for split in ('train','calibration','evaluation'):
            if any(r['split']==split and r['source_class']!='natural_observation' for r in subjects):
                reasons.append(split+': non-natural or unknown subjects cannot enter a natural-data study')
    for split,minimum in requirements['minimum_tasks'].items():
        if split not in PARTITIONS or type(minimum)is not int or minimum<0:raise ValueError('invalid coverage minimum')
        actual=len(natural_tasks[split] if requirements['require_natural'] and split in ('train','calibration','evaluation') else task_sets[split])
        if actual<minimum:reasons.append(f'{split}: {actual} qualifying underlying tasks below {minimum}')
    minimum=requirements['minimum_train_families']
    if type(minimum)is not int or minimum<1:raise ValueError('invalid family coverage minimum')
    qualifying_families={r['family'] for r in subjects if r['split']=='train' and (not requirements['require_natural'] or r['source_class']=='natural_observation')}
    if len(qualifying_families)<minimum:reasons.append('insufficient distinct training families')
    return {'ready':not reasons,'reasons':reasons,'counts':dict(counts),'natural_counts':dict(natural),'task_counts':{s:len(t) for s,t in task_sets.items()},
        'families':{s:sorted(v) for s,v in family_sets.items()},'requirements':requirements,
        'scope':'source classification is a curator claim with lineage; verified pair admission is still required'}


def validate_schedule(subjects,batches,minimum_updates=2):
    by_id={s['id']:s for s in subjects};seen=set()
    if type(minimum_updates)is not int or minimum_updates<2 or len(by_id)!=len(subjects) or len(batches)<minimum_updates:raise ValueError('distinct subjects and multiple updates required')
    for batch in batches:
        if not batch:raise ValueError('empty training batch')
        for identity in batch:
            if identity not in by_id or identity in seen or by_id[identity]['split']!='train':raise ValueError('invalid/repeated/nontraining stream input')
            seen.add(identity)
    if seen!={s['id'] for s in subjects if s['split']=='train'}:raise ValueError('training schedule coverage differs')
