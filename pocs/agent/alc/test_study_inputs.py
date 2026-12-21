"""Qualified material partitioning and job publication; no model execution."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
from artifacts.learning_material import key
from artifacts.provenance import digest,write
from runtime.study_inputs import build,assigned_partition
from runtime.repair_session import load_job


def settings(root):
    study=json.loads((Path(__file__).parent/'repair-study-config.example.json').read_text())
    study['requirements'].update(minimum_tasks={'train':2,'calibration':1,'evaluation':1,'retention':1},minimum_train_families=2)
    study['minimum_updates']=2
    write(root/'study.json',study)
    config={'schema':'alc-study-inputs.v1','output_root':str(root/'inputs'),'study_config':str(root/'study.json'),
        'seed':11,'split_weights':{'train':60,'calibration':15,'evaluation':15,'retention':10},'batch_size':1,
        'max_subjects':128,'max_jobs':8,'max_bytes':1024**2,'max_storage_bytes':16*1024**2}
    write(root/'config.json',config)
    return root/'config.json',config


def batch(root,values=None):
    folder=root/'qualified';folder.mkdir(exist_ok=True)
    rows=[]
    for i,split in enumerate(('train','train','calibration','evaluation','retention')):
        proof=root/f'proof-{i}';proof.mkdir(exist_ok=True);write(proof/'verification.json',{});write(proof/'request.json',{})
        rows.append({'candidate_key':f'candidate-{i}','decision_key':f'decision-{i}','status':'approved','route':'repair',
            'producer_split':split,'source_class':'natural_observation','task_key':f'task-{i}','family':f'family-{i}',
            'source_ref':f'source:{i}','binding':{'model':'bound-fixture'},
            'verification_manifest':{'path':str(proof/'verification.json'),'sha256':digest(proof/'verification.json')}})
    if values is not None:rows=values(rows)
    (folder/'decisions.jsonl').write_text(''.join(json.dumps(r)+'\n' for r in rows))
    write(folder/'manifest.json',{'decisions_sha256':digest(folder/'decisions.jsonl')})
    return folder,rows


class StudyInputTests(unittest.TestCase):
    def test_builds_source_bound_jobs_and_reserves_tasks_without_retraining(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);config,_=settings(root);source,rows=batch(root)
            result=build(source,config);self.assertTrue(result['ready']);self.assertIsNotNone(result['job'])
            job,_,ready=load_job(result['job']['path']);self.assertTrue(ready['ready'])
            self.assertEqual(len(job['batches']),2)
            self.assertTrue(all('pair' not in s and 'case' not in s and 'qualification_decision' in s for s in job['subjects']))
            held={s['id'] for s in job['subjects'] if s['split']!='train'}
            self.assertFalse(held&{v for b in job['batches'] for v in b})
            again=build(source,config);self.assertEqual(len(again['jobs']),1);self.assertIsNone(again['job'])
            self.assertFalse(again['ready'])

    def test_stable_unassigned_membership_and_producer_partitions(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);_,config=settings(root)
            old={str(i):assigned_partition({'producer_split':'unassigned'},config,str(i)) for i in range(20)}
            extended={str(i):assigned_partition({'producer_split':'unassigned'},config,str(i)) for i in reversed(range(40))}
            self.assertEqual(old,{k:extended[k] for k in old})
            self.assertEqual(assigned_partition({'producer_split':'evaluation'},config,'anything'),'evaluation')
            with self.assertRaises(ValueError):assigned_partition({'producer_split':'unknown'},config,'anything')

    def test_controlled_unknown_incomplete_and_duplicate_tasks_do_not_create_natural_data(self):
        for change in ('controlled','unknown','pending','missing_task','duplicate'):
            with tempfile.TemporaryDirectory() as name:
                root=Path(name);config,_=settings(root)
                def modify(rows):
                    if change in ('controlled','unknown'):rows[0]['source_class']='controlled_experiment' if change=='controlled' else 'unknown'
                    if change=='pending':rows[0]['status']='pending'
                    if change=='missing_task':rows[0]['task_key']=None
                    if change=='duplicate':rows[1]['task_key']=rows[0]['task_key'];rows[1]['family']=rows[0]['family']
                    return rows
                source,_=batch(root,modify);result=build(source,config)
                self.assertFalse(result['ready']);self.assertIsNone(result['job']);self.assertFalse(list((root/'inputs').glob('job-*')))

    def test_positive_sources_are_not_reclassified_as_repairs(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);config,_=settings(root)
            def modify(rows):
                rows[0]['route']='positive';return rows
            source,_=batch(root,modify);result=build(source,config)
            job,_,_=load_job(result['job']['path'])
            self.assertEqual([s['route'] for s in job['subjects']].count('positive'),1)

    def test_corruption_and_partition_policy_changes_are_rejected(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);config,_=settings(root);source,_=batch(root);result=build(source,config)
            Path(result['job']['path']).write_text('{}')
            with self.assertRaises(ValueError):build(source,config)
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);config,_=settings(root);source,_=batch(root);build(source,config)
            value=json.loads(config.read_text());value['seed']+=1;write(config,value)
            with self.assertRaisesRegex(ValueError,'partition policy'):build(source,config)

    def test_task_or_family_partition_conflict_is_not_silently_repaired(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);config,_=settings(root)
            study=json.loads((root/'study.json').read_text());study['requirements']['split_unit']='family';write(root/'study.json',study)
            def modify(rows):rows[2]['family']=rows[0]['family'];return rows
            source,_=batch(root,modify)
            with self.assertRaisesRegex(ValueError,'partition unit'):build(source,config)


if __name__=='__main__':unittest.main()
