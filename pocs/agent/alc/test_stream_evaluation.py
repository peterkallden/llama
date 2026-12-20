"""Native adapter wiring with explicit model-free mocks, not model evidence."""
from pathlib import Path
import tempfile
from runtime.stream_evaluation import dataset_oracle_verifier
import unittest
from unittest.mock import patch
from types import SimpleNamespace
import numpy as np
from runtime.stream_evaluation import NativeStreamEvaluator
import test_positive_state as fixtures


class StreamEvaluationTests(unittest.TestCase):
    def test_existing_native_engine_gets_locked_candidates_and_held_cases(self):
        p,_,_=fixtures.PositiveStateTests().fixture();calls=[]
        reference=SimpleNamespace(records={'scenario':{'row':{'before':[1.,0.]},'state':np.array([2.,0.])}})
        def native(*args,**kwargs):
            calls.append((args,kwargs));self.assertTrue((Path(args[1]).parent/'candidate-lock.json').exists())
            return {'responses':[]}
        def verify(folder,report,arm,subjects):
            return {'scenario':{'known':True,'passed':True,'parser_checked':False,'parser_valid':False,'format_applicable':False}}
        protocol={'model':'m','model_sha256':'msha','functional':'binary','functional_sha256':'bsha','binding':{'layer':0},'capture_parent':{},'parent_artifact':{'fixture':True}}
        with tempfile.TemporaryDirectory() as folder,patch('runtime.stream_evaluation.verify_bindings'),patch('runtime.stream_evaluation.read_reference_capture',return_value=reference),patch('runtime.stream_evaluation.load_predictor',return_value=p),patch('runtime.stream_evaluation.logits',return_value={'scenario':[1.]}),patch('runtime.stream_evaluation.native',side_effect=native):
            adapter=NativeStreamEvaluator(Path(folder),protocol,Path('capture'),verify)
            rows=adapter({'candidate':p},[{'id':'case','split':'retention','case':{'scenario':'scenario','split':'evaluation','chat':{'prompt':'x'}}}],'calibration')
            self.assertEqual(rows['candidate'][0]['cohort'],'retention')
            self.assertEqual(calls[0][1]['arm_names'],['identity','retention_reference','candidate'])
            many={f'candidate-{i}':p for i in range(11)}
            combined=adapter(many,[{'id':'case','split':'retention','case':{'scenario':'scenario','split':'evaluation','chat':{'prompt':'x'}}}],'calibration')
            self.assertEqual(set(combined),set(many));self.assertEqual(len(calls),3)
            self.assertTrue(all(len(kwargs['arm_names'])<=12 for _,kwargs in calls))
            with self.assertRaises(ValueError):adapter({'candidate':p},[{'id':'case','split':'evaluation'}],'calibration')

    def test_unsupported_semantic_verification_is_unknown_not_text_fidelity(self):
        verify=dataset_oracle_verifier({'links':[]})
        subjects=[{'id':'case','case':{'scenario':'s','chat':{'prompt':'x'}}}]
        report={'responses':[{'scenario':'s','arm':'candidate','text':'same as original'}]}
        result=verify(Path('.'),report,'candidate',subjects)['s']
        self.assertFalse(result['known']);self.assertFalse(result['passed'])
        self.assertFalse(result['format_applicable'])
