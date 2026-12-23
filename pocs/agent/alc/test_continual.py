"""Continual-learning contracts: replay, immutable versions and reference-only input."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import numpy as np
from artifacts.predictors import export_model
from artifacts.provenance import digest
from artifacts.captures import read_reference_capture
from artifacts.sideband_store import VersionStore
from learning.sideband import ContinualSideband
from numerics.incremental import update_predictor
from runtime.reference_learning import observations_from_capture

BINDING={'model_sha256':'teacher','architecture':'numeric','layer':0,'operation':'ffn_residual','width':2}


def parameters(raw=False):
    p={'input_mean':np.zeros(2),'input_scale':np.array(1.),'target_mean':np.zeros(2)}
    p.update({'raw':np.zeros((3,2))} if raw else {'encoder':np.zeros((3,1)),'decoder':np.array([[1.,0.]])})
    return {k:np.asarray(v,dtype=np.float32) for k,v in p.items()}


def observation(name,before,delta):
    return {'id':name,'source':{'kind':'original_reference',**BINDING},'before':before,
            'after':(np.asarray(before)+delta).tolist()}


class ContinualTests(unittest.TestCase):
    def make(self,root,*,raw=False,**options):
        artifact,_=export_model(root,'base',parameters(raw))
        seed=[observation('old',[1.,0.],[0.,0.])]
        return ContinualSideband.create(root/'store',artifact,BINDING,seed,**options)

    def test_existing_model_is_prior_and_nonorthogonal_decoder_is_preserved(self):
        p=parameters();p['encoder'][:]=.2;p['decoder'][:]=[2.,0.]
        before=np.array([[1.,1.],[1.,0.]]);after=before+[[1.,0.],[0.,0.]];w=np.array([1.,2.]);penalty=.1
        updated=update_predictor(p,before,after,w,penalty)
        x=np.c_[before,np.ones(2)];error=after-before-(x @ p['encoder']) @ p['decoder'];w=w/w.mean()
        delta=np.linalg.solve(4*x.T @ (w[:,None]*x)+penalty*np.eye(3),x.T @ (w[:,None]*error) @ p['decoder'].T)
        np.testing.assert_allclose(updated['encoder'],p['encoder']+delta,rtol=1e-6,atol=1e-7)
        for key in ('decoder','input_mean','input_scale','target_mean'):np.testing.assert_array_equal(updated[key],p[key])

    def test_replay_reduces_forgetting_on_known_linear_example(self):
        p=parameters();old=np.array([[1.,0.]]);new=np.array([[1.,1.]])
        without=update_predictor(p,new,new+[[1.,0.]],np.ones(1),.01)
        both=np.r_[new,old];with_replay=update_predictor(p,both,both+[[1.,0.],[0.,0.]],np.ones(2),.01)
        from artifacts.predictors import predict
        self.assertLess(float(np.sum(predict(with_replay,old[0])**2)),float(np.sum(predict(without,old[0])**2)))
        self.assertLess(float(np.sum((predict(with_replay,new[0])-[1.,0.])**2)),1.)

    def test_prepare_publish_pin_restart_and_rollback(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner=self.make(root);baseline_hash=digest(root/'base.npz');old=learner.open_request();initial=old.predict([1.,1.]).copy()
            self.assertEqual(learner.observe([observation('new',[1.,1.],[1.,0.])]),1)
            version=learner.prepare_update();self.assertEqual(learner.status()['current'],'v00000000')
            with self.assertRaisesRegex(ValueError,'previously published'):learner.rollback(version)
            self.assertEqual(learner.status()['pending_observations'],1)
            learner.publish(version);new=learner.open_request()
            self.assertGreater(float(new.predict([1.,1.])[0]),.5)
            np.testing.assert_array_equal(old.predict([1.,1.]),initial)
            with self.assertRaises(ValueError):new.parameters['encoder'][0,0]=99
            reopened=ContinualSideband(root/'store');self.assertEqual(reopened.status()['current'],version)
            reopened.rollback('v00000000',expected_current=version)
            np.testing.assert_array_equal(reopened.open_request().predict([1.,1.]),initial)
            self.assertEqual(digest(root/'base.npz'),baseline_hash)

    def test_added_observations_survive_publication_and_stale_candidates_fail(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name),max_versions=4)
            learner.observe([observation('one',[1.,1.],[1.,0.])]);one=learner.prepare_update();two=learner.prepare_update()
            learner.observe([observation('two',[2.,1.],[1.,0.])]);learner.publish(one)
            self.assertEqual(learner.status()['pending_observations'],1)
            before=(learner.store.root/'STATE.json').read_bytes()
            with self.assertRaisesRegex(ValueError,'stale'):learner.publish(two)
            self.assertEqual((learner.store.root/'STATE.json').read_bytes(),before)

    def test_replay_pending_and_version_bounds_and_noop_dedup(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name),replay_capacity=2,replay_sample=1,max_pending=1,max_versions=2)
            self.assertEqual(learner.observe([observation('old',[1.,0.],[0.,0.])]),0)
            self.assertIsNone(learner.update())
            old=learner.open_request()
            for i in range(5):
                row=observation(f'new{i}',[float(i),1.],[1.,0.]);learner.observe([row])
                with self.assertRaisesRegex(ValueError,'budget exceeded'):learner.observe([observation('overflow',[9.,9.],[1.,0.])])
                learner.update();self.assertEqual(learner.observe([row]),0)
                status=learner.status();self.assertLessEqual(status['replay_observations'],2);self.assertLessEqual(len(status['retained_versions']),2)
            self.assertEqual(old.version,'v00000000');np.testing.assert_array_equal(old.predict([1.,1.]),[0.,0.])

    def test_reference_binding_and_failure_are_atomic(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name));row=observation('bad',[1.,1.],[1.,0.]);row['source']['kind']='sideband_prediction'
            with self.assertRaisesRegex(ValueError,'original reference'):learner.observe([row])
            row['source']['kind']='original_reference';row['source']['model_sha256']='other'
            with self.assertRaisesRegex(ValueError,'binding mismatch'):learner.observe([row])
            self.assertEqual(learner.status()['pending_observations'],0)
            learner.observe([observation('good',[1.,1.],[1.,0.])]);v=learner.prepare_update();before=(learner.store.root/'STATE.json').read_bytes()
            with patch.object(VersionStore,'save_state',side_effect=OSError('simulated publication failure')):
                with self.assertRaises(OSError):learner.publish(v)
            self.assertEqual((learner.store.root/'STATE.json').read_bytes(),before)
            learner.publish(v);self.assertEqual(learner.status()['current'],v)

    def test_corruption_and_concurrent_writer_are_not_silently_accepted(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name))
            with learner.store.locked():
                with self.assertRaisesRegex(RuntimeError,'busy'):learner.open_request()
            p=learner.store.root/'versions/v00000000/parameters.npz';p.write_bytes(p.read_bytes()+b'changed')
            with self.assertRaisesRegex(ValueError,'artifact changed'):learner.open_request()

    def test_full_predictor_and_deterministic_restart(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);(root/'a').mkdir();(root/'b').mkdir()
            a=self.make(root/'a',raw=True,replay_capacity=2,replay_sample=1)
            b=self.make(root/'b',raw=True,replay_capacity=2,replay_sample=1)
            for i in range(3):
                rows=[observation(f's{i}',[float(i),1.],[1.,0.])]
                a.observe(rows);b.observe(rows);a.update();b.update();b=ContinualSideband(root/'b/store')
            np.testing.assert_array_equal(a.open_request().parameters['raw'],b.open_request().parameters['raw'])
            self.assertEqual(a.status()['replay_observations'],b.status()['replay_observations'])

    def test_live_capture_replacement_bypasses_the_historical_cache(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name)
            def write_capture(after):
                base={'scenario':'s','split':'train','layer':0,'sequence':0,'position':0,'token':1}
                rows=[{'kind':'manifest','schema':'alc-observations.v1','reference_execution':True,
                       'layout':'qwen2-qwen3-single-token-reference.v1','disabled':False,'width':2,'layers':[0],'architecture':'numeric'},
                      {'kind':'observation',**base,'operation':'attention','before':[0.,0.],'after':[1.,0.],'delta':[1.,0.]},
                      {'kind':'observation',**base,'operation':'ffn','before':[1.,0.],'after':[after,0.],'delta':[after-1,0.]},
                      {'kind':'logits','scenario':'s','split':'train','position':0,'values':[0.,1.]},
                      {'kind':'completion','scenarios':1}]
                (root/'observed.jsonl').write_text(''.join(json.dumps(r)+'\n' for r in rows))
                (root/'provenance.json').write_text(json.dumps({'status':'complete','model_sha256':'teacher','captures':{'observed':digest(root/'observed.jsonl')}}))
            write_capture(2.);read_reference_capture(root,0,'teacher')
            write_capture(3.);binding,rows=observations_from_capture(root,0)
            self.assertEqual(rows[0]['after'],[3.,0.]);self.assertEqual(binding,BINDING)

    def test_parent_change_during_background_training_rejects_candidate(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name));learner.observe([observation('one',[1.,1.],[1.,0.])]);learner.update()
            learner.observe([observation('two',[2.,1.],[1.,0.])])
            original=update_predictor
            def race(*args, **kwargs):
                learner.rollback('v00000000')
                return original(*args, **kwargs)
            with patch('learning.sideband.update_predictor',side_effect=race):
                with self.assertRaisesRegex(ValueError,'changed during training'):learner.prepare_update()
            self.assertEqual(learner.status()['current'],'v00000000')
            self.assertEqual(learner.status()['pending_observations'],1)

    def test_rollback_restores_replay_state_and_corrupt_replay_is_rejected(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name));learner.observe([observation('one',[1.,1.],[1.,0.])]);version=learner.update()
            self.assertEqual(learner.status()['reference_observations_seen'],2)
            learner.rollback('v00000000');self.assertEqual(learner.status()['reference_observations_seen'],1)
            learner.rollback(version)
            p=learner.store.root/'versions'/version/'replay.json';p.write_text('{}')
            with self.assertRaisesRegex(ValueError,'replay changed'):learner.open_request()

    def test_old_observation_still_in_reservoir_is_not_counted_as_fresh(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);artifact,_=export_model(root,'base',parameters())
            rows=[observation(f'old{i}',[float(i),0.],[0.,0.]) for i in range(100)]
            learner=ContinualSideband.create(root/'store',artifact,BINDING,rows,replay_capacity=1,replay_sample=1,max_pending=1)
            replay=json.loads((root/'store/versions/v00000000/replay.json').read_text());remembered=replay['observations'][0]
            self.assertNotIn(remembered['key'],replay['recent_keys'])
            self.assertEqual(learner.observe([remembered]),0)
            self.assertEqual(learner.status()['reference_observations_seen'],100)

    def test_explicit_no_replay_control_keeps_memory_but_trains_only_fresh_rows(self):
        with tempfile.TemporaryDirectory() as name:
            learner=self.make(Path(name),replay_sample=0)
            learner.observe([observation('new',[1.,1.],[1.,0.])]);version=learner.update()
            manifest=json.loads((learner.store.root/'versions'/version/'manifest.json').read_text())
            self.assertEqual(manifest['diagnostics']['replay_observations'],0)
            self.assertEqual(manifest['diagnostics']['fresh_observations'],1)
            self.assertEqual(learner.status()['replay_observations'],2)
