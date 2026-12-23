"""Admission contracts and numerical queue plumbing; not model quality evidence."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from artifacts.learning_material import resource_record
from artifacts.provenance import digest, write
from runtime.material_sources import ResourceReader
from runtime.material_qualification import qualify, request_for, verification_key
from runtime.learning_cycle import tick
from test_learning_material import resource
from test_material_qualification import IDENTITY, BINDING
from test_learning_cycle import fixture


def admission(root, mode='ask', approved=True):
    source = {'kind':'learning_decision','schema_version':1,'schema':'learning-decision.v1',
        'namespace_id':'ns','session_id':'session','project_id':'project','turn_id':'turn',
        'stage':'reasoning','task_fingerprint':'task','source_class':'controlled_experiment','replayable_text_input':True,
        'execution_identity':{'kind':'base','model_sha256':'test-model'},
        'context':{'messages':[{'role':'user','content':'Research context'}],'tools':[],
            'grammar':'root ::= "supported finding"','n_predict':64},
        'output':{'content':'supported finding','status':'completed','stop':'eos'}}
    candidate = resource(root,'decision',source,purpose='learning_decision')
    payload = {'kind':'learning_admission','schema':'learning-admission.v1','schema_version':1,
        'source_decision_ref':'decision','objective':'reference_imitation','task_fingerprint':'task',
        'producer_split':'train','status':'approved' if approved else 'pending',
        'assessment':{'source_ref':'decision','retain':True,'confidence':0.9,'reuse':0.8,'reason':'Useful substep'},
        'thresholds':{'min_confidence':0.75,'min_reuse':0.65},'semantic_verification':'model_assessed',
        'permission':{'mode':mode,'state':'approved' if approved else 'pending',
            'question_operation':'turn:learning:exact','response':{'action':'accept','content':{'train':approved}}}}
    descriptor = resource(root,'admission',payload,purpose='learning_admission')
    descriptor.update(source_provider='learning',source_tool='learning_admission')
    return source,payload,descriptor,candidate


class LearningAdmissionTests(unittest.TestCase):
    def test_ask_and_standing_permission_use_identical_quality_gates(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name)
            for mode in ('ask','always_train'):
                source,payload,descriptor,candidate=admission(root,mode)
                row=resource_record('source',descriptor,ResourceReader([descriptor,candidate],root))
                self.assertTrue(row['available_for_study'],row['issues'])
                self.assertEqual(row['source_payload'],payload)
                self.assertEqual(row['contexts']['conditioned']['payload']['messages'],source['context']['messages'])
                decision=qualify(row,IDENTITY,BINDING)
                self.assertEqual(decision['route'],'reference_imitation')
                self.assertEqual(decision['reasons'],['bound_verification_missing'])
                request=request_for(row,IDENTITY,BINDING)
                evidence={'binding':BINDING,'reference_execution':True,'verification_key':verification_key(request),
                    'objective':'reference_imitation','semantic_verification':'model_assessed'}
                qualified=qualify(row,IDENTITY,BINDING,evidence)
                self.assertEqual(qualified['status'],'approved')
                self.assertEqual(qualified['semantic_verification'],'model_assessed')
                self.assertNotIn('verification_summary',qualified)
                self.assertFalse(qualified['training_ready'])

    def test_missing_permission_never_becomes_a_training_approval(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name)
            for mode in ('ask','always_train','collect_only'):
                _,_,descriptor,candidate=admission(root,mode,False)
                row=resource_record('source',descriptor,ResourceReader([descriptor,candidate],root))
                self.assertFalse(row['available_for_study'])
                self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'pending')

    def test_bad_quality_binding_scope_and_origin_do_not_pass(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name)
            for change in ('score','retain','reply','scope','stop','origin'):
                source,payload,_,_=admission(root)
                if change=='score':payload['assessment']['confidence']=0.2
                if change=='retain':payload['assessment']['retain']=False
                if change=='reply':payload['permission']['response']['content']['train']=False
                if change=='scope':source['session_id']='another'
                if change=='stop':source['output']['stop']='limit'
                candidate=resource(root,'decision',source,purpose='learning_decision')
                descriptor=resource(root,'admission',payload,purpose='learning_admission')
                descriptor.update(source_provider='forged' if change=='origin' else 'learning',source_tool='learning_admission')
                row=resource_record('source',descriptor,ResourceReader([descriptor,candidate],root))
                self.assertFalse(row['available_for_study'],change)
                self.assertNotEqual(qualify(row,IDENTITY,BINDING)['status'],'approved')

    def test_reference_training_prepares_same_store_without_publication(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);learner,cycle,*_=fixture(root)
            config=json.loads(cycle.read_text());config['jobs']=[]
            batch=root/'qualification';batch.mkdir();capture=root/'run/capture';capture.mkdir(parents=True)
            fields=('model','observer','functional','oracle','gpu_layers','cache_type','context_size',
                    'max_prompt_tokens','response_tokens','timeout_seconds')
            write(capture.parent/'verification.json',{'execution_identity':dict.fromkeys(fields,'test')})
            write(capture.parent/'request.json',{'route':'reference_imitation','producer_split':'train'})
            decisions=[{'candidate_key':'approved','status':'approved','route':'reference_imitation'},
                {'candidate_key':'reference','status':'approved','route':'original_reference','source_capture':str(capture),
                 'capture_split':'train','producer_split':'train','source':{'scenario':'saved'},
                 'source_origin':{'objective':'reference_imitation','candidate_key':'approved'}}]
            (batch/'decisions.jsonl').write_text(''.join(json.dumps(d)+'\n' for d in decisions))
            write(batch/'manifest.json',{'schema':'alc-qualification-batch.v1','decisions_sha256':digest(batch/'decisions.jsonl'),'sources':{}})
            config['reference_qualification']=str(batch);write(cycle,config)
            binding=learner.status()['config']['binding'];before=learner.status()['current']
            rows=[{'id':'one','source':{'kind':'original_reference',**binding},'before':[1.,0.],'after':[1.,1.]}]
            with patch('runtime.qualification_reference.verify_run') as verify, patch('runtime.reference_learning.observations_from_capture',return_value=(binding,rows)):
                result=tick(cycle)
                self.assertIsNotNone(result['reference_learning']['prepared'])
                self.assertEqual(result['reference_learning']['queued'],1)
                self.assertFalse(result['reference_learning']['published'])
                self.assertEqual(learner.status()['current'],before)
                again=tick(cycle)
                self.assertEqual(again['reference_learning'],result['reference_learning'])
                self.assertEqual(verify.call_count,1)
                state_path=learner.store.root/'learning/STATE.json'
                state=json.loads(state_path.read_text());state.pop('reference_batches')
                write(state_path,state)
                recovered=tick(cycle)
                self.assertEqual(recovered['reference_learning']['prepared'],result['reference_learning']['prepared'])
                self.assertEqual(recovered['reference_learning']['queued'],0)
                self.assertEqual(learner.status()['current'],before)


# This exporter is the existing native regression executable, not a model pilot.
import os
import subprocess
@unittest.skipUnless(os.environ.get('ALC_ADMISSION_PRODUCER'),'explicit native admission producer required')
class NativeAdmissionTests(unittest.TestCase):
    def test_native_host_permissions_import_without_semantic_relabeling(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);exported=root/'native.json'
            subprocess.run([os.environ['ALC_ADMISSION_PRODUCER']],env={**os.environ,'ALC_NATIVE_ADMISSION_EXPORT':str(exported)},
                check=True,capture_output=True,timeout=60)
            values=json.loads(exported.read_text());descriptors=[]
            for uri,payload in values.items():
                purpose=payload['kind']
                descriptor=resource(root,uri,payload,namespace='test',session='ingress',project='',purpose=purpose)
                descriptor['turn_id']=payload.get('turn_id','turn');descriptor.update(source_provider='learning',source_tool=purpose)
                descriptors.append(descriptor)
            reader=ResourceReader(descriptors,root)
            admissions=[resource_record('native',d,reader) for d in descriptors if d['purpose']=='learning_admission']
            approved=[r for r in admissions if r['available_for_study']]
            self.assertTrue(approved,[r['issues'] for r in admissions])
            self.assertEqual({r['source_payload']['permission']['mode'] for r in approved},{'ask','always_train'})
            self.assertTrue(any(r['source_payload']['status']=='declined' for r in admissions))
            self.assertTrue(all(r['source_payload']['semantic_verification']=='model_assessed' for r in approved))

if __name__=='__main__':unittest.main()
