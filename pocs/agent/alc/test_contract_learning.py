"""Positive source isolation, context preservation and explicit state-view identity."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
import numpy as np
from artifacts.captures import ReferenceCapture
from runtime.positive_contract import positive_inputs,write_state_probes,CONDITIONS
from evaluation.contract_learning import matches_subset,score_response


class ContractStudyTests(unittest.TestCase):
    def fixture(self):
        cases=[{'scenario':'training','split':'train','chat':{'prompt':'first','tools':[{'name':'example'}],'tool_output_format':'dsl'}},
               {'scenario':'held','split':'evaluation','chat':{'prompt':'second','tools':[{'name':'example'}],'tool_output_format':'dsl'}}]
        response={'tool_parse_valid':True,'text':'open! example','tool_call':{'name':'example','arguments':{}},'stop':'eog','tokens':[1]}
        capsule={'schema':'alc-positive-dsl-contract-proposal.v1','derived_slot_explanation':'Bind declared slots to values.',
            'positive_examples':[{'scenario':'training','partition':'train','request':'first','correct_response':response['text'],'parsed_call':response['tool_call']}]}
        return cases,capsule,{'training':response,'held':copy.deepcopy(response)}

    def test_views_preserve_user_input_tools_and_partition(self):
        cases,capsule,original=self.fixture();saved=copy.deepcopy(cases)
        variants=positive_inputs(cases,capsule,original)
        self.assertEqual(len(variants),6);self.assertEqual(cases,saved)
        self.assertEqual({v['condition'] for v in variants},set(CONDITIONS))
        for v in variants:
            base=next(c for c in cases if c['scenario']==v['base_scenario'])
            self.assertEqual(v['split'],base['split']);self.assertEqual(v['chat']['tools'],base['chat']['tools'])
            self.assertEqual(v['chat']['messages'][-1],{'role':'user','content':base['chat']['prompt']})
            self.assertNotIn('prompt',v['chat'])

    def test_held_or_changed_positive_examples_are_rejected(self):
        for field,value,reason in [('scenario','held','training sources'),('correct_response','wrong','parser-verified'),('request','other','request differs')]:
            cases,capsule,original=self.fixture();capsule['positive_examples'][0][field]=value
            with self.assertRaisesRegex(ValueError,reason):positive_inputs(cases,capsule,original)
        cases,capsule,original=self.fixture();original['training']['tool_parse_valid']=False
        with self.assertRaisesRegex(ValueError,'parser-verified'):positive_inputs(cases,capsule,original)

    def test_state_probe_keeps_base_prefix_and_distinct_alternative_states(self):
        cases,_,_=self.fixture();cases=cases[:1]
        ref=ReferenceCapture({'architecture':'qwen2','width':2,'prefill_batch':128},
            {'training':{'row':{'split':'train'},'state':np.array([1.,2.]),'tokens':[5,6]}})
        parent={'model':'model','model_sha256':'sha','prior_config':{'binding':{'layer':0}},'max_prompt_tokens':64}
        states={'training':{condition:np.array([3.,4.]) for condition in CONDITIONS}}
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);manifest=write_state_probes(root,parent,ref,cases,16,states)
            rows=[json.loads(line) for line in (root/'probes.jsonl').read_text().splitlines()]
            self.assertEqual(rows[1]['tokens'],[5,6]);self.assertEqual(rows[1]['reference_after'],[1.,2.])
            self.assertEqual(rows[1]['arms'][1]['values'],[3.,4.]);self.assertEqual(manifest['horizon'],0)

    def test_intent_subsets_allow_output_alias_but_not_extra_requested_measures(self):
        self.assertTrue(matches_subset({'name':'x','arguments':{'value':1,'as':'total'}},{'name':'x','arguments':{'value':1}}))
        self.assertFalse(matches_subset([1,2],[1]));self.assertFalse(matches_subset(True,1))
        self.assertFalse(score_response({'tool_parse_valid':False,'stop':'eog','text':'bad','tokens':[1]}, {})['intent_fields_match'])
