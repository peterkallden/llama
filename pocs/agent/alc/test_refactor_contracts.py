"""Boundary contracts for the responsibility refactor, without model execution."""
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import numpy as np
from artifacts.captures import read_reference_capture
from artifacts.predictors import export_model, load_predictor
from artifacts.provenance import snapshot_sources, verify_sources
from evaluation.answers import answer_transitions
from evaluation.impact import estimate_norm_impact
from calibration_validation import predictions


class RefactorContracts(unittest.TestCase):
    def test_reference_reading_does_not_require_a_legacy_predictor(self):
        row={'before':[1.,2.],'after':[3.,4.],'position':0,'token':42,'scenario':'s'}
        captured=({'model_sha256':'m'},{'width':2},{(0,'ffn'):[row]},{(0,'s'):row})
        with patch('artifacts.captures.capture_rows',return_value=captured):
            capture=read_reference_capture(Path('/missing-legacy-fit'),0,'m')
            self.assertEqual(capture.records['s']['tokens'],[42])
            np.testing.assert_array_equal(capture.records['s']['state'],[3.,4.])
            self.assertNotIn('errors',capture.records['s'])
            with self.assertRaisesRegex(ValueError,'model mismatch'):
                read_reference_capture(Path('/missing-legacy-fit'),0,'other')

    def test_nested_snapshots_validate_the_original_producer_independently(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);sources=snapshot_sources(root)
            self.assertIn('artifacts/captures.py',sources)
            self.assertFalse(any('__pycache__' in n for n in sources))
            verify_sources(sources,root/'sources')
            file=root/'sources/artifacts/captures.py';file.write_text(file.read_text()+'\n# changed\n')
            with self.assertRaisesRegex(ValueError,'bound input changed'):
                verify_sources(sources,root/'sources')

    def test_predictor_bytes_and_fp32_reload_contract(self):
        with tempfile.TemporaryDirectory() as name:
            receipt,parameters=export_model(Path(name),'linear',{'input_mean':np.zeros(2),'input_scale':np.array(1.),
                'target_mean':np.zeros(2),'raw':np.eye(3,2)})
            loaded=load_predictor(receipt)
            for key in loaded:np.testing.assert_array_equal(loaded[key],parameters[key])
            receipt['parameter_bytes']+=4
            with self.assertRaisesRegex(ValueError,'size differs'):
                load_predictor(receipt)

    def test_answer_correctness_is_separate_from_original_preservation(self):
        report={'reference_tasks':{'s':{'expected_choice':0}},'comparisons':[
            {'scenario':'s','step':0,'arm':'identity','reference_choice':1,'candidate_choice':1},
            {'scenario':'s','step':0,'arm':'fixed','reference_choice':1,'candidate_choice':0}]}
        result=answer_transitions(report)
        self.assertEqual(result['fixed']['corrected_original'],1)
        self.assertEqual(result['identity']['unchanged_wrong'],1)
        self.assertEqual(result['fixed']['degraded_original'],0)

    def test_direct_norm_forecast_matches_the_legacy_numeric_contract(self):
        report={'response_profiles':[{'scenario':'s','profile':{'key':'numeric','state_norm':10.,'curves':[
            {'amplitudes':[1.,2.],'positive_kl':[.2,.9],'negative_kl':[.3,.8]} for _ in range(4)]},
            'errors':[{'name':'new','coefficients':[.7],'outside_squared':0.,'actual_kl':0.}]}]}
        model={'response_scale':1.3,'outside_scale':0.,'response_observed':True,'outside_observed':False}
        design={'scales':[.1,.2]}
        old,_=predictions(report,model,'context_only',design,['new'])
        new=estimate_norm_impact(report['response_profiles'],{'s':.7},model,design)
        np.testing.assert_array_equal(new.values,old[:,0])
        self.assertIn('estimated KL',new.to_dict()['evidence'])
        self.assertNotIn('comparisons',new.to_dict())

    def test_nonfinite_forecast_is_unavailable_not_a_measured_value(self):
        profiles=[{'scenario':'s','profile':{'state_norm':10.,'curves':[
            {'amplitudes':[1.,2.],'positive_kl':[.2,.9],'negative_kl':[.3,.8]}]}}]
        model={'response_scale':1.,'outside_scale':0.,'response_observed':True}
        result=estimate_norm_impact(profiles,{'s':float('nan')},model,{'scales':[.1,.2]}).to_dict()
        self.assertEqual(result['values'],[None])
        self.assertEqual(result['eligible_contexts'],0)
        self.assertIsNone(result['mean_eligible'])
