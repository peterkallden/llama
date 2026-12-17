import unittest
from typing import Any
import numpy as np
from functional_condensation_math import balanced_group_basis
from calibration_validation import numerical_contexts,predictions
from balanced_measurement import score_estimators,METHODS
from measurement_transfer import PRIMARY
from calibration_cases import fixtures


class BalancedBasisTests(unittest.TestCase):
    def test_group_scale_and_sample_count_invariance(self):
        a=np.array([[100.,0,0],[0,30.,0]]);b=np.array([[0,0,.001],[0,.0001,0]])
        basis,info=balanced_group_basis([a,b],2)
        changed,_=balanced_group_basis([a*1e100,np.tile(b*1e-100,(5,1))],2)
        np.testing.assert_allclose(basis.T @ basis,changed.T @ changed,atol=1e-12)
        np.testing.assert_allclose(basis @ basis.T,np.eye(2),atol=1e-12)
        self.assertEqual(info['group_weights'],[.5,.5])
        self.assertGreater(info['group_captured_energy'][0],.9)
        self.assertGreater(info['group_captured_energy'][1],.9)

    def test_small_group_is_not_erased_by_large_group_energy(self):
        a=np.array([[100.,0,0],[0,30.,0]]);b=np.array([[0,0,.001],[0,.0001,0]])
        raw=np.linalg.svd(np.r_[a,b],full_matrices=False)[2][0]
        balanced,_=balanced_group_basis([a,b],1)
        self.assertGreater(abs(raw[0]),.99);self.assertGreater(abs(balanced[0,2]),.99)
        # Equal trace is not a promise of equal captured energy when rank is limited.

    def test_invalid_or_zero_groups_fail_without_inventing_directions(self):
        for groups,rank in (([],1),([np.zeros((2,3))],1),([np.ones((2,3)),np.ones((2,4))],1),
                            ([np.array([[np.nan]])],1),([np.ones((2,3))],2),([np.eye(3)],True)):
            with self.assertRaises(ValueError):balanced_group_basis(groups,rank)


class BalancedControlTests(unittest.TestCase):
    def test_radial_controls_preserve_error_norm_and_isotropy(self):
        report={'response_profiles':[{'profile':{'key':'numeric','state_norm':10.,'curves':[
            {'amplitudes':[10.],'positive_kl':[400.],'negative_kl':[400.]} for _ in range(4)]},
            'errors':[{'name':'numeric','coefficients':[.3,.4,0.,0.],'outside_squared':.36,'actual_kl':.536}]}]}
        span=numerical_contexts(report,'span_isotropic',['numeric'])[0]
        context=numerical_contexts(report,'context_only',['numeric'])[0]
        self.assertAlmostEqual(span['errors'][0]['coefficients'][0],.5)
        self.assertEqual(span['errors'][0]['outside_squared'],.36)
        self.assertAlmostEqual(context['errors'][0]['coefficients'][0]**2,.61)
        self.assertEqual(context['errors'][0]['outside_squared'],0.)
        self.assertEqual(report['response_profiles'][0]['profile']['key'],'numeric')

    def test_valid_isotropic_span_metric_does_not_require_axis_information(self):
        report: dict[str,Any]={'response_profiles':[]}
        for j in range(16):
            errors=[]
            for i,name in enumerate(PRIMARY):
                energy=(i+1)*(1+j/32)
                coefficients=[np.sqrt(energy),0.,0.,0.] if i%2==0 else [0.,0.,0.,0.]
                outside=0. if i%2==0 else energy
                actual=4*sum(c*c for c in coefficients)+outside
                errors.append({'name':name,'coefficients':coefficients,'outside_squared':outside,'actual_kl':actual})
            report['response_profiles'].append({'profile':{'key':'numeric','state_norm':10.,'curves':[
                {'amplitudes':[10.],'positive_kl':[400.],'negative_kl':[400.]} for _ in range(4)]},'errors':errors})
        models: dict[str,Any]={}
        design={'scales':[1.]}
        for method in METHODS:
            model={'response_scale':0. if method=='geometry' else (.25 if method=='context_only' else 1.),
                'outside_scale':0. if method=='context_only' else 1.,'response_observed':method!='geometry',
                'outside_observed':method!='context_only','ranking_valid':True}
            values,actual=predictions(report,model,method,design,PRIMARY)
            model['validation']={'eligible_contexts':16,'mae':float(np.mean(np.abs(values-actual)))}
            models[method]=model
        result=score_estimators(report,models,design)
        self.assertTrue(result['span_weighting_passed']['span_isotropic'])
        self.assertTrue(result['functional_prediction_passed']['response'])
        self.assertFalse(result['axis_weighting_passed'])

    def test_base800_is_separate_from_consumed_and_reserved_values(self):
        old=[row for rows in fixtures().values() for row in rows]
        for role,base in (('transfer_evaluation',600),('transfer_condensation_final',700)):
            old.extend(fixtures(((role,16,base),))[role])
        questions={row['text'].split('\nA:')[0] for row in old}
        fresh=fixtures((('balanced_evaluation',16,800),))['balanced_evaluation']
        self.assertTrue(all(row['text'].split('\nA:')[0] not in questions for row in fresh))


if __name__=='__main__':unittest.main()
