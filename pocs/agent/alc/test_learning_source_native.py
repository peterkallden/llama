"""Actual C++ producer -> resource import -> qualification -> study assessment."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from artifacts.learning_material import resource_record
from artifacts.provenance import digest,write
from runtime.material_sources import ResourceReader
from runtime.qualification_session import run
from runtime.study_inputs import build
from test_learning_material import resource
from test_qualification_session import fixture
from test_study_inputs import settings

PRODUCER=os.environ.get('ALC_SOURCE_PRODUCER')


@unittest.skipUnless(PRODUCER,'explicit native source producer required')
class NativeLearningSourceTests(unittest.TestCase):
    def test_cpp_source_keeps_exact_contract_origin_and_held_out_partition(self):
        assert PRODUCER is not None
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);exported=root/'native.json'
            subprocess.run([PRODUCER],env={**os.environ,'ALC_NATIVE_SOURCE_EXPORT':str(exported)},check=True,capture_output=True,timeout=30)
            values=json.loads(exported.read_text());descriptors=[]
            for uri,payload in values.items():
                purpose='flydelta_teaching_relation' if payload.get('kind')=='flydelta_teaching_relation' else 'context'
                descriptors.append(resource(root,uri,payload,namespace='consumer-namespace',purpose=purpose))
            relation=next(d for d in descriptors if d['purpose']=='flydelta_teaching_relation')
            row=resource_record('native-producer',relation,ResourceReader(descriptors,root))
            self.assertTrue(row['available_for_study'],row['issues'])
            self.assertEqual(row['split'],'evaluation');self.assertEqual(row['source_class'],'controlled_experiment')
            self.assertEqual(row['contexts']['conditioned']['payload']['messages'][0]['content'],'Exact post-presentation context')
            self.assertEqual(row['contexts']['conditioned']['payload']['tool_output_format'],'dsl')
            imported,qualification=fixture(root,[row])
            result=run(imported,qualification)
            decisions=[json.loads(line) for line in (Path(result['current'])/'decisions.jsonl').read_text().splitlines()]
            self.assertEqual(decisions[0]['route'],'positive');self.assertEqual(decisions[0]['status'],'pending')
            self.assertEqual(decisions[0]['source_class'],'controlled_experiment');self.assertEqual(decisions[0]['producer_split'],'evaluation')
            config,_=settings(root);assessment=build(result['current'],config)
            self.assertFalse(assessment['ready']);self.assertIsNone(assessment['job'])
            self.assertFalse(list((root/'inputs').glob('job-*')))

    def test_live_observation_exports_positive_evidence_without_fabricated_control(self):
        from runtime.material_qualification import qualify
        from test_material_qualification import IDENTITY,BINDING
        assert PRODUCER is not None
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);exported=root/'live.json'
            subprocess.run([PRODUCER],env={**os.environ,'ALC_NATIVE_LIVE_EXPORT':str(exported)},check=True,capture_output=True,timeout=30)
            values=json.loads(exported.read_text());descriptors=[]
            for uri,payload in values.items():
                purpose=payload.get('kind') if payload.get('kind') in ('flydelta_verified_execution','flydelta_observed_recovery') else 'context'
                descriptor=resource(root,uri,payload,purpose=purpose)
                descriptor.update(source_provider='flydelta',source_tool=purpose)
                descriptors.append(descriptor)
            reader=ResourceReader(descriptors,root)
            records=[resource_record('native-live',d,reader) for d in descriptors if d['purpose'] in ('flydelta_verified_execution','flydelta_observed_recovery')]
            self.assertEqual(len(records),2)
            positive=next(r for r in records if r['kind']=='verified_execution')
            diagnostic=next(r for r in records if r['kind']=='observed_recovery')
            self.assertTrue(positive['available_for_study'],positive['issues'])
            self.assertEqual(set(positive['contexts']),{'conditioned','failed'})
            self.assertEqual(positive['contexts']['failed']['source_ref'],positive['source_payload']['failed_context_ref'])
            self.assertIn('failed',diagnostic['contexts'])
            self.assertIn('failed_context_ref',positive['source_payload'])
            self.assertNotIn('control_ref',positive['source_payload'])
            self.assertEqual(positive['source_class'],'controlled_experiment')
            self.assertEqual(positive['split'],'evaluation')
            self.assertEqual(positive['verifier']['oracle_revision'],'v1')
            self.assertEqual(positive['verifier']['expected_decision']['arguments']['measures'],
                             [{'function':'sum','column':'amount'}])
            self.assertEqual(qualify(positive,IDENTITY,BINDING)['reasons'],['bound_verification_missing'])
            self.assertIn('host_verification_missing',qualify(diagnostic,IDENTITY,BINDING)['reasons'])

    def test_existing_workflow_proofs_feed_live_import_without_custom_verifier(self):
        from runtime.material_qualification import qualify
        from test_material_qualification import IDENTITY,BINDING
        assert PRODUCER is not None
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);exported=root/'workflow.json'
            subprocess.run([PRODUCER],env={**os.environ,'ALC_NATIVE_WORKFLOW_EXPORT':str(exported)},check=True,capture_output=True,timeout=30)
            values=json.loads(exported.read_text());descriptors=[]
            for uri,payload in values.items():
                purpose=payload.get('kind') if payload.get('kind')=='flydelta_verified_execution' else 'context'
                descriptor=resource(root,uri,payload,purpose=purpose)
                descriptor.update(source_provider='flydelta',source_tool=purpose);descriptors.append(descriptor)
            descriptor=next(d for d in descriptors if values[d['uri']].get('verification_scope')=='workflow_result_requirement')
            row=resource_record('native-workflow',descriptor,ResourceReader(descriptors,root))
            self.assertTrue(row['available_for_study'],row['issues'])
            self.assertEqual(row['source_class'],'controlled_experiment')
            self.assertEqual(row['verifier']['requirement']['value']['measures'],['count','mean'])
            self.assertEqual(row['source_payload']['intent_origin'],'model_task_interpretation')
            self.assertEqual(qualify(row,IDENTITY,BINDING)['reasons'],['bound_verification_missing'])

    def test_generic_checks_and_grounded_answers_reuse_import_and_native_verifier(self):
        from runtime.material_qualification import qualify,request_for
        from runtime.qualification_reference import cases_for
        from test_material_qualification import IDENTITY,BINDING
        oracle=os.environ.get('ALC_CONTRACT_ORACLE')
        if not oracle:self.skipTest('explicit native contract oracle required')
        assert oracle is not None
        assert PRODUCER is not None
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);exported=root/'general.json'
            subprocess.run([PRODUCER],env={**os.environ,'ALC_NATIVE_GENERAL_EXPORT':str(exported)},check=True,capture_output=True,timeout=30)
            values=json.loads(exported.read_text());descriptors=[]
            for uri,payload in values.items():
                purpose=payload.get('kind') if payload.get('kind')=='flydelta_verified_execution' else 'context'
                descriptor=resource(root,uri,payload,purpose=purpose)
                descriptor.update(source_provider='flydelta',source_tool=purpose);descriptors.append(descriptor)
            reader=ResourceReader(descriptors,root);rows={}
            for descriptor in descriptors:
                scope=values[descriptor['uri']].get('verification_scope')
                if scope not in ('declared_workflow_checks','declared_source_claims'):continue
                row=resource_record('native-general',descriptor,reader)
                self.assertTrue(row['available_for_study'],row['issues'])
                self.assertEqual(row['source_class'],'controlled_experiment')
                self.assertEqual(qualify(row,IDENTITY,BINDING)['reasons'],['bound_verification_missing'])
                self.assertEqual(len(cases_for(request_for(row,IDENTITY,BINDING))[0]),1)
                rows[scope]=row
            self.assertEqual(set(rows),{'declared_workflow_checks','declared_source_claims'})
            self.assertEqual(len({r['source_payload']['task_fingerprint'] for r in rows.values()}),1)
            self.assertEqual(len({r['group_key'] for r in rows.values()}),1)
            checks=rows['declared_workflow_checks']['verifier'];answer=rows['declared_source_claims']
            self.assertEqual(answer['contexts']['conditioned']['payload']['response_contract'],'grounded_draft_dsl')
            self.assertNotIn('model_tools',answer['contexts']['conditioned']['payload'])
            raw=answer['source_payload']['observed_response']
            changed=json.loads(json.dumps(checks['executed_call']));changed['arguments']['dataset']='dataset://other'
            unmatched=json.loads(json.dumps(checks['executed_call']));unmatched['arguments']['max_scan_rows']=1
            probes=[{'scenario':'checks-pass','verifier':checks,'parser_valid':True,'tool_call':checks['executed_call']},
                {'scenario':'checks-fail','verifier':checks,'parser_valid':True,'tool_call':changed},
                {'scenario':'checks-unmatched','verifier':checks,'parser_valid':True,'tool_call':unmatched}]
            for scenario,text in [('claims-pass',raw),('claims-other-wording',raw.replace(raw.split('\n')[0],'answer: The checked figures are listed below.')),('claims-wrong-value',raw.replace('value: 3','value: 42')),
                                  ('claims-drop-fact',raw.split('\nclaim: E2')[0])]:
                probes.append({'scenario':scenario,'verifier':answer['verifier'],'parser_valid':False,'text':text})
            source=root/'oracle.json';target=root/'verdicts.json';source.write_text(json.dumps(probes))
            subprocess.run([oracle,str(source),str(target)],check=True,capture_output=True,timeout=30)
            verdicts=json.loads(target.read_text());self.assertEqual([v['passed'] for v in verdicts],[True,False,False,True,True,False,False])
            self.assertFalse(verdicts[2]['known'])
            self.assertTrue(verdicts[3]['parser_valid'])
            self.assertFalse(verdicts[5]['known'])


if __name__=='__main__':unittest.main()
