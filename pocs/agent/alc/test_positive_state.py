"""Typed positive targets reuse the numerical update without weakening reference admission."""
import copy
import unittest
import numpy as np
from learning.positive_state import fit_positive_states


class PositiveStateTests(unittest.TestCase):
    def fixture(self):
        parameters={'input_mean':np.zeros(2,dtype=np.float32),'input_scale':np.array(1.,dtype=np.float32),
            'target_mean':np.zeros(2,dtype=np.float32),'encoder':np.zeros((3,1),dtype=np.float32),'decoder':np.array([[1.,0.]],dtype=np.float32)}
        binding={'model_sha256':'m','architecture':'qwen2','layer':0,'width':2,'operation':'ffn_residual'}
        pair={'kind':'cross_context_state_candidate','partition':'train','binding':binding,'base_scenario':'base','view_scenario':'positive',
            'base_capture_sha256':'base-sha','target_capture_sha256':'target-sha','base_before':[1.,0.],'target_after':[2.,0.]}
        return parameters,binding,pair

    def test_positive_state_update_preserves_basis_budget_and_parent(self):
        p,b,pair=self.fixture();original=copy.deepcopy(p)
        updated,metrics=fit_positive_states(p,[pair],[],b,.02)
        self.assertLess(metrics['positive_state_mse_after'],metrics['positive_state_mse_before'])
        for name in p:np.testing.assert_array_equal(p[name],original[name])
        for name in ('decoder','input_mean','input_scale','target_mean'):np.testing.assert_array_equal(updated[name],p[name])
        self.assertEqual(sum(v.nbytes for v in updated.values()),sum(v.nbytes for v in p.values()))

    def test_held_or_mislabeled_targets_are_rejected(self):
        for field,value in [('partition','evaluation'),('kind','original_reference'),('target_capture_sha256',''),('target_after',[1.])]:
            p,b,pair=self.fixture();pair[field]=value
            with self.assertRaises(ValueError):fit_positive_states(p,[pair],[],b,.02)

    def test_original_replay_contract_remains_separate(self):
        p,b,pair=self.fixture()
        replay={'id':'r','source':{'kind':'original_reference',**b},'before':[0.,1.],'after':[0.,1.]}
        _,metrics=fit_positive_states(p,[pair],[replay],b,.02)
        self.assertEqual(metrics['positive_targets'],1);self.assertEqual(metrics['replay_targets'],1)
        replay['source']['kind']='cross_context_state_candidate'
        with self.assertRaisesRegex(ValueError,'original reference'):fit_positive_states(p,[pair],[replay],b,.02)
