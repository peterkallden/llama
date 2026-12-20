"""Model-free orchestration controls; these fixtures are not natural model data."""
import copy
import unittest
import numpy as np
from runtime.repair_study import study_readiness,validate_schedule
from learning.repair_stream import run_repair_stream
from test_growth_selection import observations,policy
import test_repair_learning as fixture


def setup():
    p,b,_,_,links,ref,scores=fixture.RepairLearningTests().fixture()
    from runtime.repair_learning import verified_pairs
    pairs,_=verified_pairs(links,ref,scores,b,'capture','receipts');a=pairs[0]
    second=copy.deepcopy(a);second['base_scenario']='second';second['view_scenario']='second-positive';second['base_before']=[0.,1.]
    subjects=[{'id':i,'task_key':i,'family':family,'split':split,'source_class':'controlled_experiment','source_refs':['fixture']} for i,family,split in
        [('first','f1','train'),('second','f2','train'),('r','f3','calibration'),('old','f4','retention'),('final','f5','evaluation')]]
    subjects[0]['pair']=a;subjects[1]['pair']=second
    requirements={'split_unit':'task','require_natural':False,'minimum_tasks':{'train':2,'calibration':1,'evaluation':1,'retention':1},'minimum_train_families':2}
    config={'requirements':requirements,'seed':7,'repair_replay_capacity':4,'repair_replay_sample':2,'penalty':.02,
        'growth_dimensions':[0,1],'max_parameter_bytes':1000}
    return p,b,subjects,config


class RepairStreamTests(unittest.TestCase):
    def test_no_natural_data_means_no_evaluation_or_fake_updates(self):
        p,b,s,c=setup();c['requirements']['require_natural']=True
        def forbidden(*args):raise AssertionError('must not evaluate or publish')
        result=run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),forbidden,forbidden)
        self.assertFalse(result['readiness']['ready']);self.assertFalse(result['updates']);self.assertIsNone(result['final'])

    def test_task_paraphrases_and_family_leakage_rejected(self):
        _,_,s,c=setup();s[2]['task_key']='first'
        with self.assertRaises(ValueError):study_readiness(s,c['requirements'])
        _,_,s,c=setup();s[2]['family']='f1';c['requirements']['split_unit']='family'
        with self.assertRaises(ValueError):study_readiness(s,c['requirements'])
        _,_,s,c=setup();s[1]['task_key']='first'
        self.assertFalse(study_readiness(s,c['requirements'])['ready'])
        with self.assertRaises(ValueError):validate_schedule(s,[['first'],['r']])

    def test_multiple_updates_replay_and_final_only_after_choices_locked(self):
        p,b,s,c=setup();parent=copy.deepcopy(p);calls=[];saved=[]
        def evaluate(models,subjects,phase):
            calls.append((phase,[x['id'] for x in subjects]))
            if phase=='calibration':return {i:observations() for i in models}
            self.assertEqual(len(saved),4)
            self.assertEqual([x['id'] for x in subjects],['final'])
            return {i:[{'case_id':'final','split':'evaluation','known':True,'passed':True}] for i in models}
        result=run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),evaluate,lambda name,p,meta:saved.append((name,meta)))
        self.assertEqual(result['repair_replay_seen'],2);self.assertEqual(result['updates'][1]['repair_replay_count'],1)
        self.assertEqual([x[0] for x in calls],['calibration','calibration','evaluation'])
        self.assertEqual(len(result['final']),5)
        for k in p:np.testing.assert_array_equal(p[k],parent[k])

    def test_repair_replay_continues_across_sessions_and_cannot_enter_held_out_tasks(self):
        p,b,s,c=setup()
        def evaluate(models,subjects,phase):
            if phase=='calibration':return {i:observations() for i in models}
            return {i:[{'case_id':'final','split':'evaluation'}] for i in models}
        first=run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),evaluate,lambda *a:None)
        second=run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),evaluate,lambda *a:None,initial_replay=first['repair_replay'])
        self.assertEqual(second['repair_replay_seen'],4)
        self.assertEqual(len({p['base_scenario'] for p in second['repair_replay']['observations']}),len(second['repair_replay']['observations']))
        s[2]['task_key']='first'
        # A previous training task cannot become held out even after changing its new ID.
        s[0]['task_key']='renamed-train'
        with self.assertRaisesRegex(ValueError,'overlaps'):
            run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),evaluate,lambda *a:None,initial_replay=first['repair_replay'])

    def test_no_feasible_candidate_keeps_parent_and_reports_rejection(self):
        p,b,s,c=setup();saved=[]
        def evaluate(models,subjects,phase):
            if phase=='calibration':return {i:observations(False) for i in models}
            return {i:[{'case_id':'final','split':'evaluation'}] for i in models}
        result=run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),evaluate,lambda name,v,meta:saved.append(copy.deepcopy(v)))
        for values in saved:
            for k in p:np.testing.assert_array_equal(values[k],p[k])
        self.assertTrue(all(step['selection']['adaptive']['selected'] is None for step in result['updates']))

    def test_mutating_measurement_or_mislabeled_phase_is_rejected(self):
        p,b,s,c=setup()
        def bad(models,subjects,phase):
            next(iter(models.values()))['encoder'][:]=100
            return {i:observations() for i in models}
        with self.assertRaisesRegex(ValueError,'mutated'):run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),bad,lambda *a:None)
        def leak(models,subjects,phase):
            rows=observations();rows[0]['split']='evaluation'
            return {i:copy.deepcopy(rows) for i in models}
        with self.assertRaisesRegex(ValueError,'partition'):run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),leak,lambda *a:None)

    def test_controlled_subjects_cannot_sneak_into_natural_training(self):
        _,_,subjects,config=setup();config['requirements']['require_natural']=True
        for row in subjects:
            if row['split'] in ('train','calibration','evaluation'):row['source_class']='natural_observation'
        self.assertTrue(study_readiness(subjects,config['requirements'])['ready'])
        extra=copy.deepcopy(subjects[0]);extra.update(id='extra',task_key='extra',source_class='controlled_experiment');subjects.append(extra)
        result=study_readiness(subjects,config['requirements'])
        self.assertFalse(result['ready']);self.assertTrue(any('non-natural' in r for r in result['reasons']))

    def test_learned_repair_forgetting_is_tracked_without_final_leakage(self):
        p,b,s,c=setup();c['measure_seen_training']=True;saved=[];phases=[]
        def evaluate(models,subjects,phase):
            phases.append(phase)
            if phase=='calibration':return {i:observations() for i in models}
            if phase=='training_diagnostic':
                return {i:[{'case_id':x['id'],'split':'train','known':True,'passed':not(len(saved)==4 and x['id']=='first')} for x in subjects] for i in models}
            self.assertEqual(len(saved),4)
            return {i:[{'case_id':'final','split':'evaluation'}] for i in models}
        r=run_repair_stream(p,s,[['first'],['second']],[],b,c,policy(),evaluate,lambda *a:saved.append(a[0]))
        self.assertEqual(phases,['calibration','training_diagnostic','calibration','training_diagnostic','evaluation'])
        self.assertEqual(r['updates'][1]['acquired_repair_retention']['adaptive']['lost_known'],1)
