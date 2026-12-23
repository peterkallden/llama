"""Versioned consolidation and measured-selection controls; no model-quality proof."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
import sys
try:
    import numpy as np
except ImportError:
    sys.exit(77)
from artifacts.predictors import export_model,predict,predictor_identity
from artifacts.provenance import digest,write
from learning.sideband import ContinualSideband
from learning.consolidation import candidates,configuration
from numerics.refactor import refactor_latent_basis
from numerics.growth import grow_compact
from evaluation.preservation import receipt as preservation_receipt
from test_refactor import parameters
from test_continual import observation,BINDING
from test_learning_cycle import fixture
from runtime.learning_cycle import tick


def receipt(parent,candidate):
    identity=predictor_identity(candidate)
    return {'consolidation':{'parent_identity':predictor_identity(parent),'candidate_identity':identity,
        'calibration_inherited':False,'update_prior':'function','selection':{'selected':'fixture'}},
        'validation':{'accepted':True,'receipt_sha256':'test-only-numerical-fixture','representation_identity':identity,
            'preservation':preservation_receipt(identity,[],{})}}


class ConsolidationTests(unittest.TestCase):
    def make(self,root):
        p=parameters(width=2,rank=2);p['encoder'][:,1]=p['encoder'][:,0]*2
        p['decoder']=np.eye(2,dtype=np.float32)
        artifact,_=export_model(root,'parent',p)
        learner=ContinualSideband.create(root/'store',artifact,BINDING,[observation('old',[1.,0.],[0.,0.])])
        e,d,_=refactor_latent_basis(p['encoder'],p['decoder'],1)
        return learner,p,{**p,'encoder':e,'decoder':d}

    def test_prepare_pin_publish_restart_next_update_and_rollback(self):
        with tempfile.TemporaryDirectory() as name:
            learner,parent,candidate=self.make(Path(name));pinned=learner.open_request();initial=learner.status()
            v=learner.prepare_consolidated(candidate,expected_parent=initial['current'],max_parameter_bytes=initial['parameter_bytes'],
                repair_replay={},**receipt(parent,candidate))
            self.assertEqual(learner.status()['current'],'v00000000');np.testing.assert_array_equal(pinned.parameters['decoder'],parent['decoder'])
            state=learner.store.state();_,manifest,replay=learner._version(state,v)
            self.assertEqual(manifest['representation_identity'],predictor_identity(candidate))
            self.assertEqual(manifest['diagnostics']['update_prior'],'function')
            self.assertEqual(manifest['diagnostics']['consolidation']['rank'],1)
            self.assertFalse(manifest['diagnostics']['consolidation']['calibration_inherited'])
            learner.publish(v);self.assertEqual(ContinualSideband(learner.store.root).status()['current'],v)
            learner.observe([observation('new',[0.,1.],[.2,.3])]);u=learner.prepare_update()
            _,updated,_=learner._version(learner.store.state(),u)
            self.assertEqual(updated['diagnostics']['update_prior'],'function')
            learner.publish(u);learner.rollback('v00000000',expected_current=u)
            np.testing.assert_array_equal(learner.open_request().parameters['decoder'],parent['decoder'])
            self.assertEqual(learner.status()['replay_observations'],initial['replay_observations'])

    def test_old_append_contract_still_rejects_reorganized_or_smaller_decoder(self):
        with tempfile.TemporaryDirectory() as name:
            learner,parent,candidate=self.make(Path(name))
            with self.assertRaisesRegex(ValueError,'axes'):
                learner.prepare_validated(candidate,expected_parent='v00000000',max_parameter_bytes=1000,
                    repair_replay={},validation={'accepted':True,'receipt_sha256':'test-only'})

    def test_fresh_binding_validation_budget_and_parent_checks_are_atomic(self):
        with tempfile.TemporaryDirectory() as name:
            learner,parent,candidate=self.make(Path(name));args=receipt(parent,candidate)
            base={'expected_parent':'v00000000','max_parameter_bytes':1000,'repair_replay':{}}
            original=(learner.store.root/'STATE.json').read_bytes()
            for field,value in [('parent_identity','old'),('candidate_identity','other'),('calibration_inherited',True),('update_prior','encoder')]:
                wrong=copy.deepcopy(args);wrong['consolidation'][field]=value
                with self.assertRaises(ValueError):learner.prepare_consolidated(candidate,**base,**wrong)
                self.assertEqual((learner.store.root/'STATE.json').read_bytes(),original)
            for key,value in [('accepted',False),('representation_identity','other')]:
                wrong=copy.deepcopy(args);wrong['validation'][key]=value
                with self.assertRaises(ValueError):learner.prepare_consolidated(candidate,**base,**wrong)
            with self.assertRaises(ValueError):learner.prepare_consolidated(candidate,**{**base,'max_parameter_bytes':1},**args)
            v=learner.prepare_consolidated(candidate,**base,**args);learner.publish(v)
            with self.assertRaisesRegex(ValueError,'changed'):learner.prepare_consolidated(candidate,**base,**args)

    def test_candidate_methods_keep_parent_immutable_and_report_actual_bytes(self):
        p=parameters();parent=copy.deepcopy(p)
        rows=np.random.default_rng(42).normal(size=(12,7))
        values,skipped=candidates(p,{'ranks':[1,2,3,'numerical'],'methods':['algebraic','statistical']},rows)
        self.assertEqual(len(values),6);self.assertEqual(skipped,[])
        for v in values.values():
            self.assertEqual(v['consolidation']['parameter_bytes'],sum(a.nbytes for a in v['parameters'].values()))
            self.assertEqual(v['consolidation']['candidate_identity'],predictor_identity(v['parameters']))
        for k in p:np.testing.assert_array_equal(p[k],parent[k])
        with self.assertRaisesRegex(ValueError,'validated metric'):candidates(p,{'ranks':[1],'methods':['functional']},rows)

    def test_functional_candidate_uses_supplied_metric_without_claiming_approval(self):
        p=parameters();rows=np.random.default_rng(1).normal(size=(12,7))
        values,_=candidates(p,{'ranks':[1],'methods':['functional']},rows,
            output_metric={'basis':np.eye(7)[:1],'weights':[5.],'outside':1.})
        self.assertFalse(values['functional_r1']['consolidation']['functional_approval'])

    def test_multiple_grow_merge_cycles_retain_learned_function_in_same_store(self):
        with tempfile.TemporaryDirectory() as name:
            learner,parent,candidate=self.make(Path(name));learner.store.config()
            for cycle in range(3):
                active=learner.open_request();p=dict(active.parameters)
                if cycle:
                    p,_=grow_compact(p,[[0.,1.],[1.,0.]],1,1000)
                e,d,_=refactor_latent_basis(p['encoder'],p['decoder'],1)
                q={**p,'encoder':e,'decoder':d}
                before=np.array([.3,-.2]);np.testing.assert_allclose(predict(q,before),predict(p,before),atol=2e-6)
                v=learner.prepare_consolidated(q,expected_parent=active.version,max_parameter_bytes=1000,
                    repair_replay={},**receipt(active.parameters,q));learner.publish(v)
                self.assertEqual(len(learner.open_request().parameters['decoder']),1)
            self.assertEqual(learner.status()['current'],'v00000003')

    def test_existing_background_cycle_stages_consolidation_without_publication(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,cycle,job,runner,calls=fixture(root,False)
            data=json.loads(job.read_text());data['config']['consolidation']={'ranks':[1,2,'numerical'],'methods':['algebraic','statistical']}
            data['config']['measure_seen_training']=True;write(job,data)
            result=tick(cycle,runner);record=next(iter(result['jobs'].values()))
            self.assertEqual(record['status'],'prepared');self.assertEqual(result['current'],'v00000000')
            candidate,manifest,_=learner._version(learner.store.state(),record['version'])
            self.assertEqual(manifest['diagnostics']['kind'],'consolidated')
            self.assertEqual(manifest['diagnostics']['update_prior'],'function')
            self.assertEqual(manifest['diagnostics']['consolidation']['parent_identity'],predictor_identity(learner.open_request().parameters))
            self.assertEqual(len(manifest['diagnostics']['consolidation']['steps']),2)
            self.assertEqual(len(calls),1)
            # Idempotent existing recovery path does not retrain.
            tick(cycle,lambda *a:self.fail('prepared study reran'))

    def test_final_veto_never_reselects_or_prepares_a_fallback(self):
        from test_learning_cycle import NumericalEvaluator
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as name:
            learner,cycle,job,runner,_=fixture(Path(name),False)
            data=json.loads(job.read_text());data['config']['consolidation']={'ranks':[1],'methods':['algebraic']};write(job,data)
            with patch.object(NumericalEvaluator,'final_pass',False):result=tick(cycle,runner)
            self.assertEqual(next(iter(result['jobs'].values()))['status'],'rejected')
            self.assertEqual(learner.status()['retained_versions'],['v00000000'])

    def test_runtime_export_reads_published_restructured_rank_without_activation(self):
        from export_runtime import export_runtime
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);p=parameters(width=2,rank=2)
            artifact,_=export_model(root,'parent',p)
            learner=ContinualSideband.create(root/'store',artifact,{**BINDING,'architecture':'qwen2'})
            e,d,_=refactor_latent_basis(p['encoder'],p['decoder'],1);q={**p,'encoder':e,'decoder':d}
            version=learner.prepare_consolidated(q,expected_parent='v00000000',max_parameter_bytes=1000,
                repair_replay={},**receipt(p,q))
            export_runtime(learner.store.root,root/'before.json')
            self.assertEqual(json.loads((root/'before.json').read_text())['rank'],2)
            learner.publish(version);state=(learner.store.root/'STATE.json').read_bytes()
            export_runtime(learner.store.root,root/'after.json')
            doc=json.loads((root/'after.json').read_text());self.assertEqual(doc['rank'],1)
            self.assertEqual(state,(learner.store.root/'STATE.json').read_bytes())
            v=doc['parameters'];x=np.array([.3,-.4]);normalized=(x-v['input_mean'])/v['input_scale'][0]
            output=np.array(v['decoder']).reshape(2,1)@(np.array(v['encoder']).reshape(1,2)@normalized+v['encoder_bias'])+v['target_mean']
            np.testing.assert_allclose(output,predict(q,x),atol=1e-6)

    def test_invalid_configuration_rejected_before_study(self):
        for config in ({'ranks':[]},{'ranks':[0]},{'ranks':[True]},{'ranks':[1,1]},
                       {'ranks':[1],'methods':['unknown']},{'ranks':[1],'relative_tolerance':0.}):
            with self.assertRaises(ValueError):configuration(config)


if __name__=='__main__':unittest.main()
