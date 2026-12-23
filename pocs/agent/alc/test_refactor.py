"""Independent dense controls for the small-core numerical implementation."""
import unittest
import sys
try:
    import numpy as np
except ImportError:
    sys.exit(77)
from numerics.refactor import refactor_latent_basis,operator_distance
from numerics.incremental import update_predictor


def parameters(seed=113,width=7,rank=3):
    rng=np.random.default_rng(seed)
    return {k:np.asarray(v,np.float32) for k,v in {
        'encoder':rng.normal(size=(width+1,rank)), 'decoder':rng.normal(size=(rank,width)),
        'input_mean':rng.normal(size=width),'target_mean':rng.normal(size=width),'input_scale':np.array(2.)}.items()}


class RefactorTests(unittest.TestCase):
    def test_full_refactor_preserves_bias_and_map_after_float32_storage(self):
        p=parameters();e,d,report=refactor_latent_basis(p['encoder'],p['decoder'])
        np.testing.assert_allclose(e.astype(float)@d,p['encoder'].astype(float)@p['decoder'],rtol=2e-6,atol=2e-6)
        self.assertEqual(report['core_shape'],[3,3]);self.assertEqual(report['rank'],3)
        self.assertEqual(e.dtype,np.float32);self.assertLess(report['operator_relative_error'],2e-7)
        # Balanced nonzero singular modes have matching Gram matrices.
        np.testing.assert_allclose(e.T@e,d@d.T,rtol=2e-6,atol=2e-6)

    def test_truncation_matches_best_dense_rank_error(self):
        p=parameters();w=p['encoder'].astype(float)@p['decoder']
        for rank in (1,2):
            e,d,r=refactor_latent_basis(p['encoder'],p['decoder'],rank)
            singular=np.linalg.svd(w,compute_uv=False)
            self.assertAlmostEqual(np.linalg.norm(w-e.astype(float)@d),np.linalg.norm(singular[rank:]),places=6)
            self.assertAlmostEqual(r['operator_error_fro'],np.linalg.norm(w-e.astype(float)@d),places=7)

    def test_dependent_and_zero_maps_have_explicit_numerical_rank(self):
        e=np.array([[1.,2.],[2.,4.],[1.,2.]]);d=np.eye(2)
        a,b,r=refactor_latent_basis(e,d,1)
        self.assertEqual(r['numerical_rank'],1);np.testing.assert_allclose(a@b,e@d,atol=1e-6)
        a,b,r=refactor_latent_basis(e*0,d)
        self.assertEqual(r['numerical_rank'],0);np.testing.assert_array_equal(a@b,np.zeros_like(e))
        self.assertIsNone(operator_distance(e*0,d,a,b)['operator_relative_error'])

    def test_statistical_fit_matches_weighted_prediction_svd_not_operator_svd(self):
        # The low-energy operator axis is the only one exercised by these inputs.
        e=np.array([[10.,0.],[0.,1.],[0.,0.]]);d=np.eye(2);x=np.array([[0.,1.,1.],[0.,2.,1.]])
        a,b,geo=refactor_latent_basis(e,d,1)
        c,f,stat=refactor_latent_basis(e,d,1,inputs=x,sample_weights=[1.,3.])
        self.assertGreater(np.linalg.norm(x@(e@d-a@b)),1.)
        self.assertLess(np.linalg.norm(x@(e@d-c@f)),1e-6)
        self.assertGreater(stat['operator_error_fro'],geo['operator_error_fro'])
        self.assertLess(stat['empirical_metric_mse'],1e-12)

    def test_functional_fit_matches_fixed_metric_dense_optimum(self):
        p=parameters();rng=np.random.default_rng(42);x=rng.normal(size=(12,8));weights=np.arange(1,13)
        metric={'basis':np.eye(7)[:2],'weights':np.array([100.,.1]),'outside':1.}
        e,d,r=refactor_latent_basis(p['encoder'],p['decoder'],2,inputs=x,sample_weights=weights,output_metric=metric)
        root=np.diag(np.sqrt([100.,.1,1.,1.,1.,1.,1.]))
        target=np.sqrt(weights/weights.sum())[:,None]*(x@p['encoder'].astype(float)@p['decoder']@root)
        error=np.sqrt(weights/weights.sum())[:,None]*(x@(p['encoder'].astype(float)@p['decoder']-e.astype(float)@d)@root)
        optimal=np.linalg.norm(np.linalg.svd(target,compute_uv=False)[2:])
        self.assertAlmostEqual(np.linalg.norm(error),optimal,places=5)
        self.assertEqual(r['method'],'functional')

    def test_next_function_prior_update_is_invariant_to_general_basis_change(self):
        p=parameters();q=np.array([[4.,1.,0.],[0.,.2,0.],[0.,0.,2.]])
        rotated={k:v.copy() for k,v in p.items()}
        rotated.update(encoder=(p['encoder']@q).astype(np.float32),decoder=(np.linalg.solve(q,p['decoder'])).astype(np.float32))
        rng=np.random.default_rng(9);before=rng.normal(size=(11,7));after=before+rng.normal(size=(11,7))
        outputs=[];parameter_outputs=[]
        for state in (p,rotated):
            candidate=update_predictor(state,before,after,np.arange(1,12),.7,prior='function')
            outputs.append(candidate['encoder'].astype(float)@candidate['decoder'])
            candidate=update_predictor(state,before,after,np.arange(1,12),.7)
            parameter_outputs.append(candidate['encoder'].astype(float)@candidate['decoder'])
        np.testing.assert_allclose(*outputs,rtol=2e-5,atol=2e-6)
        self.assertGreater(np.linalg.norm(parameter_outputs[0]-parameter_outputs[1]),.01)

    def test_next_update_after_balanced_refactor_preserves_learning_function(self):
        p=parameters();e,d,_=refactor_latent_basis(p['encoder'],p['decoder']);other={**p,'encoder':e,'decoder':d}
        before=np.random.default_rng(1).normal(size=(5,7));after=before+.1
        a=update_predictor(p,before,after,np.ones(5),.1,prior='function')
        b=update_predictor(other,before,after,np.ones(5),.1,prior='function')
        np.testing.assert_allclose(a['encoder'].astype(float)@a['decoder'],b['encoder'].astype(float)@b['decoder'],atol=2e-6,rtol=2e-5)

    def test_invalid_inputs_metrics_and_ranks_fail_closed(self):
        p=parameters()
        for rank in (0,-1,True,4):
            with self.assertRaises(ValueError):refactor_latent_basis(p['encoder'],p['decoder'],rank)
        for kwargs in ({'inputs':[[float('nan')]*8]}, {'inputs':np.ones((2,8))},
                       {'sample_weights':[1.]}, {'output_metric':{}}, {'relative_tolerance':0.}):
            with self.assertRaises(ValueError):refactor_latent_basis(p['encoder'],p['decoder'],**kwargs)


if __name__=='__main__':unittest.main()
