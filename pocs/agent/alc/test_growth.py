"""Append-only capacity growth, budgets and newly representable corrections."""
import copy
import unittest
import numpy as np
from artifacts.predictors import predict
from numerics.growth import grow_compact
from learning.contrast_state import fit_contrast_states
import test_positive_state as fixtures


class GrowthTests(unittest.TestCase):
    def test_growth_preserves_parent_predictions_and_old_axes(self):
        p,_,_=fixtures.PositiveStateTests().fixture();p['encoder'][:]=.3;parent=copy.deepcopy(p)
        size=sum(v.nbytes for v in p.values())
        grown,report=grow_compact(p,[[0.,1.]],4,size+20)
        self.assertEqual(report['added_dimensions'],1);self.assertEqual(report['parameter_bytes'],size+20)
        np.testing.assert_array_equal(grown['encoder'][:,:1],p['encoder'])
        np.testing.assert_array_equal(grown['decoder'][:1],p['decoder'])
        for x in ([0.,0.],[1.,2.],[-5.,3.]):np.testing.assert_allclose(predict(grown,x),predict(p,x),atol=1e-6)
        for k in p:np.testing.assert_array_equal(p[k],parent[k])

    def test_growth_makes_outside_correction_learnable(self):
        p,b,pair=fixtures.PositiveStateTests().fixture();pair.update(kind='cross_context_state_contrast',base_after=[1.,0.],target_after=[1.,1.])
        fixed,f=fit_contrast_states(p,[pair],[],b,.02)
        grown,_=grow_compact(p,[[0.,1.]],1,1000);learned,g=fit_contrast_states(grown,[pair],[],b,.02)
        self.assertLess(g['correction_mse_after'],f['correction_mse_after']/100)
        self.assertEqual(predict(fixed,pair['base_before'])[1],0.)
        self.assertGreater(predict(learned,pair['base_before'])[1],.9)

    def test_span_and_budget_limits_do_not_force_growth(self):
        p,_,_=fixtures.PositiveStateTests().fixture();size=sum(v.nbytes for v in p.values())
        for target,budget,maximum in [([[1.,0.]],size+20,1),([[0.,0.]],size+20,1),([[0.,1.]],size+19,1),([[0.,1.]],size+20,0)]:
            same,r=grow_compact(p,target,maximum,budget);self.assertEqual(r['added_dimensions'],0)
            for k in p:np.testing.assert_array_equal(same[k],p[k])

    def test_nonorthonormal_parent_span_and_rank_ceiling(self):
        p,_,_=fixtures.PositiveStateTests().fixture();p['decoder']*=3
        grown,r=grow_compact(p,[[1.,1.],[2.,-1.]],20,1000)
        self.assertEqual(r['rank'],2);self.assertAlmostEqual(float(np.dot(grown['decoder'][0],grown['decoder'][1])),0.)

    def test_invalid_growth_inputs_rejected(self):
        p,_,_=fixtures.PositiveStateTests().fixture()
        for values,dim,budget in [([[float('nan'),0.]],1,1000),([],1,1000),([[1.]],1,1000),([[0.,1.]],-1,1000),([[0.,1.]],1,0)]:
            with self.assertRaises(ValueError):grow_compact(p,values,dim,budget)
        p['raw']=np.zeros((3,2),np.float32)
        with self.assertRaises(ValueError):grow_compact(p,[[0.,1.]],1,1000)

    def test_overcomplete_decoder_is_rejected_before_negative_rank_budget(self):
        p,_,_=fixtures.PositiveStateTests().fixture()
        p['encoder']=np.zeros((3,3),np.float32)
        p['decoder']=np.array([[1.,0.],[0.,1.],[1.,1.]],np.float32)
        with self.assertRaises(ValueError):grow_compact(p,[[0.,1.]],1,1000)
