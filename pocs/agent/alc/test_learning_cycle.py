"""End-to-end numerical lifecycle simulations, explicitly not model quality evidence."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import numpy as np
from artifacts.predictors import export_model,predict
from artifacts.provenance import digest,write
from learning.sideband import ContinualSideband
from runtime.learning_cycle import tick
from runtime.repair_session import run_session,validate_locked,load_job
from test_repair_stream import setup
from test_growth_selection import observations,policy


class NumericalEvaluator:
    model_execution=False
    final_pass=True
    def __init__(self,*args):pass
    def __call__(self,models,subjects,phase):
        rows={}
        for name,p in models.items():
            passed=float(predict(p,[1.,0.])[1])>.5
            rows[name]=[{'case_id':s['id'],'split':s['split'],'cohort':'retention' if s['split']=='retention' else 'repair',
                'known':True,'passed':True if s['split']=='retention' else passed and (phase!='evaluation' or self.final_pass),
                'reference_known':True,'reference_passed':s['split']=='retention','parser_checked':False,'parser_valid':False,
                'format_applicable':False,'measurement_kind':'observed_behavior'} for s in subjects]
        return rows


def fixture(root,automatic=True):
    p,b,subjects,config=setup();config['minimum_updates']=2;config['schema']='alc-repair-study-config.v1'
    config['acceptance_policy']={'schema':'alc-pareto-policy.v1','objectives':[{'metric':'repair_failure_rate','direction':'min'},
        {'metric':'retention_regression_rate','direction':'min'}],
        'limits':{'repair_failure_rate':{'upper':0.},'retention_regression_rate':{'upper':0.}},'max_size':1000}
    artifact,_=export_model(root,'parent',p);learner=ContinualSideband.create(root/'store',artifact,b)
    job=root/'job.json';write(job,{'schema':'alc-repair-session.v1','subjects':[{k:v for k,v in s.items() if k!='pair'} for s in subjects],
        'batches':[['first'],['second']],'config':config,'input_bindings':{}})
    cycle=root/'cycle.json';write(cycle,{'schema':'alc-learning-cycle.v1','store':str(root/'store'),'jobs':[str(job)],
        'automatic_publication':automatic,'max_jobs_per_tick':1,'max_jobs':8,'max_storage_bytes':16*1024**2,'study_timeout_seconds':60})
    calls=[]
    def admit(data,binding,output):return copy.deepcopy(subjects),{},[],{}
    def runner(job,output,store,parent,timeout):
        calls.append(parent)
        with learner.store.locked():
            state=learner.store.state();parameters,_,replay=learner._version(state)
        return run_session(job,output,parameters,b,replay['observations'],replay.get('repairs'),NumericalEvaluator,admit)
    return learner,cycle,job,runner,calls


class LearningCycleTests(unittest.TestCase):
    def test_two_updates_pareto_growth_publish_pin_restart_rollback_and_repair_replay(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,job,runner,calls=fixture(root)
            old=learner.open_request();initial=old.predict([1.,0.]).copy()
            result=tick(config,runner);record=next(iter(result['jobs'].values()))
            self.assertEqual(record['status'],'published');self.assertEqual(len(calls),1)
            new=learner.open_request();self.assertEqual(len(new.parameters['decoder']),2)
            self.assertGreater(float(new.predict([1.,0.])[1]),.5)
            np.testing.assert_array_equal(old.predict([1.,0.]),initial)
            again=tick(config,lambda *a:self.fail('completed job retrained'))
            self.assertEqual(again['studies_started'],0)
            with learner.store.locked():
                _,_,replay=learner._version(learner.store.state())
                self.assertEqual(replay['repairs']['seen'],2);self.assertEqual(len(replay['repairs']['observations']),2)
            learner.rollback('v00000000',expected_current=new.version)
            self.assertEqual(tick(config,runner)['current'],'v00000000');self.assertEqual(len(calls),1)

    def test_reference_updates_after_growth_keep_repair_replay_and_new_rank(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,_,runner,_=fixture(root)
            tick(config,runner);b=learner.status()['config']['binding']
            learner.observe([{'id':'next-reference','source':{'kind':'original_reference',**b},'before':[0.,1.],'after':[0.,1.]}])
            learner.update()
            self.assertEqual(len(learner.open_request().parameters['decoder']),2)
            with learner.store.locked():
                _,_,replay=learner._version(learner.store.state())
                self.assertEqual(replay['repairs']['seen'],2)

    def test_prepare_only_can_later_publish_without_training_again(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,_,runner,calls=fixture(root,False)
            result=tick(config,runner);record=next(iter(result['jobs'].values()))
            self.assertEqual(record['status'],'prepared');self.assertEqual(learner.status()['current'],'v00000000')
            settings=json.loads(config.read_text());settings['automatic_publication']=True;write(config,settings)
            self.assertEqual(next(iter(tick(config,runner)['jobs'].values()))['status'],'published');self.assertEqual(len(calls),1)

    def test_failed_final_validation_vetoes_without_selecting_another_candidate(self):
        with tempfile.TemporaryDirectory() as name,patch.object(NumericalEvaluator,'final_pass',False):
            root=Path(name);learner,config,_,runner,_=fixture(root)
            record=next(iter(tick(config,runner)['jobs'].values()))
            self.assertEqual(record['status'],'rejected');self.assertEqual(learner.status()['current'],'v00000000')
            tick(config,lambda *a:self.fail('consumed final subjects must not be retried'))

    def test_missing_natural_data_blocks_before_training(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,job,_,_=fixture(root)
            data=json.loads(job.read_text());data['config']['requirements']['require_natural']=True;write(job,data)
            record=next(iter(tick(config,lambda *a:self.fail('missing data must not start a study'))['jobs'].values()))
            self.assertEqual(record['status'],'blocked');self.assertEqual(learner.status()['current'],'v00000000')

    def test_completed_result_recovers_after_interruption(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,_,runner,calls=fixture(root)
            def interrupted(*args):runner(*args);raise KeyboardInterrupt()
            with self.assertRaises(KeyboardInterrupt):tick(config,interrupted)
            record=next(iter(tick(config,lambda *a:self.fail('must reuse completed study'))['jobs'].values()))
            self.assertEqual(record['status'],'published');self.assertEqual(len(calls),1)

    def test_crash_after_prepare_recovers_existing_version(self):
        import runtime.learning_cycle as cycle
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,_,runner,calls=fixture(root)
            original=cycle.atomic_json
            def interrupted(path,value):
                if any(r.get('status')=='prepared' for r in value.get('jobs',{}).values()):raise KeyboardInterrupt()
                return original(path,value)
            with patch.object(cycle,'atomic_json',side_effect=interrupted),self.assertRaises(KeyboardInterrupt):tick(config,runner)
            result=tick(config,lambda *a:self.fail('must not refit'))
            self.assertEqual(next(iter(result['jobs'].values()))['status'],'published')
            self.assertEqual(len(learner.status()['retained_versions']),2);self.assertEqual(len(calls),1)

    def test_stale_parent_and_changed_evidence_cannot_publish(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,_,runner,_=fixture(root,False)
            result=tick(config,runner);record=next(iter(result['jobs'].values()));current=learner.open_request()
            # Independently publish an ordinary trusted-reference update.
            b=learner.status()['config']['binding']
            learner.observe([{'id':'other','source':{'kind':'original_reference',**b},'before':[1.,0.],'after':[2.,0.]}]);learner.update()
            settings=json.loads(config.read_text());settings['automatic_publication']=True;write(config,settings)
            record=next(iter(tick(config,runner)['jobs'].values()))
            self.assertEqual(record['status'],'failed');self.assertNotEqual(learner.status()['current'],result['jobs'][next(iter(result['jobs']))]['version'])
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,config,_,runner,_=fixture(root,False)
            result=tick(config,runner);record=next(iter(result['jobs'].values()))
            result_path=learner.store.root/'learning'/next(iter(result['jobs']))/'results.json'
            data=json.loads(result_path.read_text());data['validation']['metrics']['repair_failure_rate']=.1;write(result_path,data)
            settings=json.loads(config.read_text());settings['automatic_publication']=True;write(config,settings)
            self.assertEqual(next(iter(tick(config,runner)['jobs'].values()))['status'],'failed')
            self.assertEqual(learner.status()['current'],'v00000000')

    def test_explicit_validation_checks_coverage_unknown_and_final_partition(self):
        _,_,subjects,_=setup();rows=observations();final={**rows[0],'case_id':'final','split':'evaluation'}
        self.assertTrue(validate_locked([final],rows,subjects,20,policy())['accepted'])
        final['known']=False;self.assertFalse(validate_locked([final],rows,subjects,20,policy())['accepted'])
        with self.assertRaises(ValueError):validate_locked([],rows,subjects,20,policy())
        final['split']='train'
        with self.assertRaises(ValueError):validate_locked([final],rows,subjects,20,policy())

    def test_growth_requires_explicit_validation_and_preserves_old_axes(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,_,_,_,_=fixture(root);p=dict(learner.open_request().parameters)
            kwargs={'expected_parent':'v00000000','max_parameter_bytes':1000,'repair_replay':{},'validation':{'accepted':True,'receipt_sha256':'test-only'}}
            p['decoder']=p['decoder'].copy();p['decoder'][0,0]=2
            with self.assertRaisesRegex(ValueError,'axes'):learner.prepare_validated(p,**kwargs)
            p=dict(learner.open_request().parameters);kwargs['validation']={'accepted':False}
            with self.assertRaisesRegex(ValueError,'validation'):learner.prepare_validated(p,**kwargs)


if __name__=='__main__':unittest.main()
