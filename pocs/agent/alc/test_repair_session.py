"""Native proof adapter contracts with explicit mocked execution; no model evidence."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from artifacts.captures import ReferenceCapture
from artifacts.learning_material import key
from artifacts.provenance import digest,write
from runtime.repair_session import admit_subjects
from runtime.qualification_reference import cases_for
import test_repair_learning as fixtures


class RepairSessionTests(unittest.TestCase):
    def data(self,root,split='train'):
        _,binding,_,_,_,reference,scores=fixtures.RepairLearningTests().fixture()
        folder=root/'proof';folder.mkdir();(folder/'capture').mkdir();(folder/'native').mkdir()
        request={'binding':binding,'verifier':{'semantic_kind':'dataset'},'verifier_sha256':'verifier',
            'contexts':{r:{'payload':{'prompt':r,'tool_output_format':'dsl','tool_schema_source':'builtin_catalog'}} for r in ('baseline','conditioned','control')}}
        cases,roles=cases_for(request)
        records={}
        for (scenario,record),role in zip(reference.records.items(),('baseline','conditioned','control')):
            records[roles[role]]=copy.deepcopy(record);records[roles[role]]['row'].update(split='discovery',after=record['state'].tolist())
        reference=ReferenceCapture(reference.manifest,records)
        execution={'model':'model','observer':'observer','functional':str(root/'functional'),'oracle':'oracle','gpu_layers':'0',
            'cache_type':'f16','context_size':128,'max_prompt_tokens':64,'response_tokens':16,'timeout_seconds':5}
        (root/'functional').write_text('fixture');(folder/'capture/observed.jsonl').write_text('fixture')
        write(folder/'native/report.json',{'execution':{}});write(folder/'request.json',request)
        write(folder/'verification.json',{'execution_identity':{**execution,'binaries':{},'libraries':{}},'artifacts':{},'input_bindings':{},
            'origin':{'source_class':'controlled_experiment','producer_split':'unassigned','task_key':'task','family':'family','source_ref':'ref'}})
        subject={'id':'subject','task_key':'task','family':'family','split':split,'source_class':'controlled_experiment','source_refs':['ref'],
            'qualification_run':str(folder)}
        data={'subjects':[subject],'input_bindings':{str(folder/name):digest(folder/name) for name in ('request.json','verification.json')}}
        evidence={'roles':{role:{'stop':'eog','oracle_known':True,'parser_valid':True,'intent_fields_match':role=='conditioned'} for role in roles}}
        return data,binding,reference,evidence

    def admit(self,root,data,binding,reference,evidence):
        output=root/'output';output.mkdir(exist_ok=True)
        with patch('runtime.repair_session.verify_run',return_value=evidence) as verify,patch('runtime.repair_session.read_reference_capture',return_value=reference):
            result=admit_subjects(data,binding,output)
            self.assertEqual(verify.call_count,1)
            return result

    def test_native_proof_is_rechecked_and_only_training_targets_are_derived(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);data,binding,reference,evidence=self.data(root)
            subjects,adapters,original,_=self.admit(root,data,binding,reference,evidence)
            self.assertEqual(subjects[0]['pair']['kind'],'verified_repair_state');self.assertEqual(len(original),3)
            self.assertEqual(subjects[0]['case']['split'],'train')
            self.assertTrue(all(r['row']['split']=='discovery' for r in reference.records.values()))
            self.assertEqual(adapters['subject']['protocol']['binding'],binding)
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);data,binding,reference,evidence=self.data(root,'evaluation')
            subjects,_,original,_=self.admit(root,data,binding,reference,evidence)
            self.assertNotIn('pair',subjects[0]);self.assertEqual(original,[])

    def test_positive_only_admission_and_fitting_do_not_require_failed_baseline(self):
        from runtime.repair_learning import fit_learning_states,learning_target_errors
        from test_repair_learning import RepairLearningTests
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);data,binding,reference,evidence=self.data(root)
            folder=Path(data['subjects'][0]['qualification_run']);request=json.loads((folder/'request.json').read_text())
            request['route']='positive';request['contexts']={'conditioned':request['contexts']['conditioned']};write(folder/'request.json',request)
            data['input_bindings'][str(folder/'request.json')]=digest(folder/'request.json')
            evidence['roles']={'conditioned':evidence['roles']['conditioned']}
            subjects,_,original,_=self.admit(root,data,binding,reference,evidence)
            pair=subjects[0]['pair'];self.assertEqual(pair['kind'],'verified_positive_state');self.assertEqual(len(original),1)
            parameters,*_=RepairLearningTests().fixture()
            fitted,_=fit_learning_states(parameters,[pair],[],binding,.02)
            self.assertLess(float((learning_target_errors(fitted,[pair])**2).sum()),float((learning_target_errors(parameters,[pair])**2).sum()))
            pair['positive_evidence']['passed']=False
            with self.assertRaises(ValueError):fit_learning_states(parameters,[pair],[],binding,.02)

    def test_shared_native_cache_uses_the_bound_source_decision_not_cache_origin(self):
        from runtime.material_qualification import verification_key
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);data,binding,reference,evidence=self.data(root)
            subject=data['subjects'][0];folder=Path(subject['qualification_run'])
            request=json.loads((folder/'request.json').read_text());request['model_identity']={};write(folder/'request.json',request)
            data['input_bindings'][str(folder/'request.json')]=digest(folder/'request.json')
            subject.update(source_class='natural_observation',source_refs=['another-source'])
            decisions=root/'decisions';decisions.mkdir()
            decision={'candidate_key':'current-source','decision_key':'current-decision','status':'approved','route':'repair',
                'source_class':'natural_observation','producer_split':'train','task_key':'task','family':'family',
                'source_ref':'another-source','binding':binding,'verification_key':verification_key(request),
                'verification_manifest':{'path':str(folder/'verification.json'),'sha256':digest(folder/'verification.json')}}
            (decisions/'decisions.jsonl').write_text(json.dumps(decision)+'\n')
            write(decisions/'manifest.json',{'decisions_sha256':digest(decisions/'decisions.jsonl')})
            subject['qualification_decision']={'batch':str(decisions),'candidate_key':'current-source','decision_key':'current-decision'}
            data['input_bindings'][str(decisions/'manifest.json')]=digest(decisions/'manifest.json')
            subjects,_,_,_=self.admit(root,data,binding,reference,evidence)
            self.assertEqual(subjects[0]['pair']['repair_evidence']['source_ref'],'another-source')
            decision['status']='pending';(decisions/'decisions.jsonl').write_text(json.dumps(decision)+'\n')
            write(decisions/'manifest.json',{'decisions_sha256':digest(decisions/'decisions.jsonl')})
            data['input_bindings'][str(decisions/'manifest.json')]=digest(decisions/'manifest.json')
            with self.assertRaises(ValueError):self.admit(root,data,binding,reference,evidence)

    def test_held_out_producer_and_origin_upgrade_are_rejected(self):
        for change in ({'producer_split':'evaluation'},{'source_class':'unknown'}):
            with tempfile.TemporaryDirectory() as name:
                root=Path(name);data,binding,reference,evidence=self.data(root)
                folder=Path(data['subjects'][0]['qualification_run']);manifest=json.loads((folder/'verification.json').read_text())
                manifest['origin'].update(change);write(folder/'verification.json',manifest)
                data['input_bindings'][str(folder/'verification.json')]=digest(folder/'verification.json')
                with self.assertRaises(ValueError):self.admit(root,data,binding,reference,evidence)

    def test_unknown_verdict_changed_targets_and_unbound_evidence_are_rejected(self):
        for change in ('unknown','pair','unbound'):
            with tempfile.TemporaryDirectory() as name:
                root=Path(name);data,binding,reference,evidence=self.data(root)
                if change=='unknown':evidence['roles']['conditioned']['oracle_known']=False
                if change=='pair':data['subjects'][0]['pair']={'fabricated':'target'}
                if change=='unbound':data['input_bindings']={}
                with patch('runtime.repair_session.verify_run',return_value=evidence),patch('runtime.repair_session.read_reference_capture',return_value=reference):
                    output=root/'output';output.mkdir()
                    with self.assertRaises(ValueError):admit_subjects(data,binding,output)


if __name__=='__main__':unittest.main()
