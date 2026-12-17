import unittest
import numpy as np
from experiment import ridge
from functional_condensation_math import metric_apply, weighted_residual_fit, metric_decoder, functional_latent_fit

class MetricLearning(unittest.TestCase):
 def setUp(self):
  rng=np.random.default_rng(77);self.x=rng.normal(size=(7,5));self.y=rng.normal(size=(7,6));self.b=np.linalg.qr(rng.normal(size=(6,2)))[0].T
 def test_identity_reduction(self):
  w=np.ones((7,2));fit=weighted_residual_fit(self.x,self.y,self.b,w,1.,.1)
  np.testing.assert_allclose(fit,ridge(self.x,self.y,.1),rtol=1e-10,atol=1e-10)
  _,d,_=metric_decoder(self.y,self.b,np.ones(2),1.,3)
  e,diag=functional_latent_fit(self.x,self.y,d,self.b,w,1.,.1)
  np.testing.assert_allclose(e,ridge(self.x,self.y @ d.T,.1),rtol=1e-10,atol=1e-10)
  self.assertLess(diag['normal_equation_relative_residual'],1e-10)
 def test_weighted_normal_equations(self):
  w=np.random.default_rng(11).uniform(.2,2,(7,2));a=weighted_residual_fit(self.x,self.y,self.b,w,.3,.2)
  gradient=self.x.T @ metric_apply(self.x @ a-self.y,self.b,w,.3)+.2*a
  self.assertLess(np.linalg.norm(gradient),1e-10)
  _,d,_=metric_decoder(self.y,self.b,np.mean(w,axis=0),.3,3)
  e,diag=functional_latent_fit(self.x,self.y,d,self.b,w,.3,.2)
  self.assertLess(diag['normal_equation_relative_residual'],1e-10)
  self.assertGreater(diag['functional_target_shift_rms'],1e-5)
 def test_metric_factor_inverse(self):
  w=np.array([.4,2.]);root=metric_apply(self.y,self.b,np.sqrt(w),np.sqrt(.3))
  np.testing.assert_allclose(metric_apply(root,self.b,1/np.sqrt(w),1/np.sqrt(.3)),self.y,atol=1e-12)
 def test_invalid_metric(self):
  with self.assertRaises(ValueError):metric_apply(self.y,self.b,np.array([0.,1.]),1.)
  with self.assertRaises(ValueError):metric_apply(self.y,np.ones_like(self.b),np.ones(2),1.)

if __name__=='__main__':unittest.main()
