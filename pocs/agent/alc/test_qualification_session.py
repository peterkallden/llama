"""Restart, caching, failed verification and immutable decision publication."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from artifacts.learning_material import key
from artifacts.provenance import digest, write
from runtime.qualification_session import run
from runtime.material_qualification import verification_key
from test_material_qualification import material, evidence, IDENTITY, BINDING


def fixture(root, rows=None, fresh=0):
    imported=root/'material';imported.mkdir()
    payload=''.join(json.dumps(row)+'\n' for row in (rows or [material()]))
    (imported/'material.jsonl').write_text(payload)
    write(imported/'manifest.json',{'schema':'alc-learning-material-import.v1','alc_topology':'single_shared',
        'material_sha256':digest(imported/'material.jsonl'),'source_receipts':[]})
    config={'schema':'alc-qualification-config.v1','output_root':str(root/'qualification'),
        'model_identity':IDENTITY,'binding':BINDING,'max_fresh_per_tick':fresh}
    if fresh:
        config['execution']={**{name:str(root/name) for name in ('model','observer','functional','oracle')},
            'gpu_layers':'auto','cache_type':'f16','context_size':128,'max_prompt_tokens':64,'response_tokens':64,'timeout_seconds':30}
    path=root/'config.json';write(path,config)
    return imported,path


class QualificationSessionTests(unittest.TestCase):

    def test_recorded_grammar_is_required_in_native_responses(self):
        from runtime.qualification_reference import validate_response_contracts
        cases=[{'scenario':'grounded','chat':{'grammar':'root ::= "OK"'}}]
        with self.assertRaisesRegex(ValueError,'grammar'):
            validate_response_contracts({'responses':[{'scenario':'grounded'}]},cases)
        validate_response_contracts({'responses':[{'scenario':'grounded','recorded_grammar_applied':True}]},cases)

    def test_missing_receipts_are_persisted_pending_and_restart_is_idempotent(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);imported,config=fixture(root)
            first=run(imported,config);second=run(imported,config)
            self.assertEqual(first['current'],second['current']);self.assertEqual(second['counts'],{'pending':1})
            self.assertEqual(len(list((root/'qualification').glob('q-*'))),1)
            self.assertTrue((Path(first['current'])/'verification-requests.json').is_file())
            self.assertFalse(second['training_executed'])

    def test_valid_cached_result_reused_and_no_fresh_model_run(self):
        row=material(True)
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);imported,path=fixture(root,[row],fresh=1)
            def execute(folder,request,execution):
                folder.mkdir();receipt=evidence(row)
                write(folder/'verification.json',{'verification_key':verification_key(request),'test_only':True,'evidence':receipt})
                return receipt
            def cached(folder,request,execution):
                return json.loads((folder/'verification.json').read_text())['evidence']
            with patch('runtime.qualification_session.execution_identity',return_value={'model':'test-only'}), \
                    patch('runtime.qualification_session.supported_oracle',return_value=True), \
                    patch('runtime.qualification_session.execute',side_effect=execute) as invoked, \
                    patch('runtime.qualification_session.verify_run',side_effect=cached):
                first=run(imported,path);second=run(imported,path)
                self.assertEqual(first['counts'],{'approved':1});self.assertEqual(second['counts'],{'approved':1})
                self.assertEqual(second['reused_verifications'],1);self.assertEqual(invoked.call_count,1)
                self.assertEqual(first['current'],second['current'])

    def test_failure_retains_pending_and_scheduler_advances(self):
        rows=[material(),material(True)];rows[1]['source_ref']='another';rows[1]['id']='another'
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);imported,path=fixture(root,rows,fresh=1);seen=[]
            def fail(folder,request,execution):
                seen.append(request['candidate_key']);raise RuntimeError('test-only transient failure')
            with patch('runtime.qualification_session.execution_identity',return_value={'model':'test-only'}), \
                    patch('runtime.qualification_session.supported_oracle',return_value=True), \
                    patch('runtime.qualification_session.execute',side_effect=fail):
                one=run(imported,path);two=run(imported,path)
                self.assertEqual(one['counts'],{'pending':2});self.assertEqual(two['counts'],{'pending':2})
                self.assertEqual(len(set(seen)),2)

    def test_current_decisions_tampering_is_not_accepted(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);imported,path=fixture(root)
            result=run(imported,path);(Path(result['current'])/'decisions.jsonl').write_text('{}\n')
            with self.assertRaises(ValueError):run(imported,path)

    def test_source_class_attestations_can_change_without_changing_execution_policy(self):
        from runtime.material_qualification import candidate_key
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);row=material(True);imported,path=fixture(root,[row])
            classes=root/'classes.json';write(classes,{})
            config=json.loads(path.read_text());config['source_classes_path']=str(classes);write(path,config)
            before=run(imported,path)
            write(classes,{candidate_key(row):'natural_observation'})
            after=run(imported,path)
            self.assertNotEqual(before['current'],after['current'])
            decision=json.loads((Path(after['current'])/'decisions.jsonl').read_text())
            self.assertEqual(decision['source_class'],'natural_observation')
            self.assertEqual(decision['status'],'pending')

    def test_resource_limits_can_change_without_resetting_model_bound_history(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);imported,path=fixture(root)
            before=run(imported,path)
            config=json.loads(path.read_text());config['max_records']=999;write(path,config)
            after=run(imported,path)
            self.assertEqual(after['counts'],{'pending':1})
            self.assertTrue(Path(before['current']).is_dir())
            config['binding']['model_sha256']='different';write(path,config)
            with self.assertRaisesRegex(ValueError,'model binding changed'):run(imported,path)

    def test_reference_capture_does_not_erase_a_parent_held_out_partition(self):
        from runtime.qualification_session import reference_decisions
        row={'id':'original','source':{'kind':'original_reference',**BINDING},'before':[1.,2.],'after':[3.,4.]}
        class Reference:
            records={'s':{'row':{'split':'discovery'}}}
        with tempfile.TemporaryDirectory() as name:
            capture=Path(name)/'capture';capture.mkdir()
            write(Path(name)/'verification.json',{'origin':{'producer_split':'evaluation','source_class':'natural_observation'}})
            config={'reference_captures':[],'binding':BINDING}
            with patch('artifacts.captures.read_reference_capture',return_value=Reference()),                     patch('runtime.qualification_session.observations_from_capture',return_value=(BINDING,[row])):
                result=reference_decisions(config,[str(capture)])[0]
            self.assertEqual(result['producer_split'],'evaluation');self.assertEqual(result['capture_split'],'discovery')
            self.assertFalse(result['training_ready'])

    def test_reference_route_reuses_original_reference_admission(self):
        from runtime.qualification_session import reference_decisions
        row={'id':'original','source':{'kind':'original_reference',**BINDING},'before':[1.,2.],'after':[3.,4.]}
        class Reference:
            records={'s':{'row':{'split':'train'}}}
        config={'reference_captures':['test-only'],'binding':BINDING}
        with patch('artifacts.captures.read_reference_capture',return_value=Reference()), \
                patch('runtime.qualification_session.observations_from_capture',return_value=(BINDING,[row])):
            results=reference_decisions(config)
        self.assertEqual(results[0]['route'],'original_reference');self.assertEqual(results[0]['status'],'approved')
        self.assertFalse(results[0]['training_ready'])
