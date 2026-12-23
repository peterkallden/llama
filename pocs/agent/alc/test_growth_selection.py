"""Measured behavior, explicit limits and equal calibration coverage."""
import copy
import unittest
from pareto import Policy,Objective,Limit
from evaluation.growth_selection import behavioral_metrics,select_growth


def observations(repair=True,retain=True):
    return [{'case_id':identity,'split':split,'cohort':cohort,'known':True,'passed':passed,
        'reference_known':True,'reference_passed':cohort=='retention','parser_checked':True,'parser_valid':True,
        'measurement_kind':'observed_behavior'} for identity,split,cohort,passed in
        [('r','calibration','repair',repair),('old','retention','retention',retain)]]


def policy():return Policy((Objective('repair_failure_rate'),Objective('retention_regression_rate')),
    (Limit('repair_failure_rate',upper=0.),Limit('retention_regression_rate',upper=0.)))


class GrowthSelectionTests(unittest.TestCase):
    def test_selects_smallest_that_meets_actual_behavior_limits(self):
        rows={'small':observations(False),'medium':observations(),'large':observations()}
        r=select_growth({'small':10,'medium':20,'large':30},rows,['r','old'],policy())
        self.assertEqual(r['selected'],'medium');self.assertIn('small',r['rejected'])
        rows['medium']=observations(True,False)
        self.assertEqual(select_growth({'small':10,'medium':20,'large':30},rows,['r','old'],policy())['selected'],'large')

    def test_unknown_or_missing_limits_cannot_create_acceptance(self):
        rows=observations();rows[0]['known']=False
        r=select_growth({'x':10},{'x':rows},['r','old'],policy());self.assertIsNone(r['selected'])
        self.assertNotIn('repair_failure_rate',r['metrics']['x'])
        self.assertIsNone(select_growth({'x':10},{'x':observations()},['r','old'])['selected'])

    def test_rejects_final_evaluation_estimates_and_unequal_coverage(self):
        for field,value in [('split','evaluation'),('measurement_kind','estimated_kl')]:
            rows=observations();rows[0][field]=value
            with self.assertRaises(ValueError):select_growth({'x':10},{'x':rows},['r','old'],policy())
        with self.assertRaises(ValueError):select_growth({'x':10},{'x':observations()[:1]},['r','old'],policy())
        rows=observations();rows.append(copy.deepcopy(rows[0]))
        with self.assertRaises(ValueError):behavioral_metrics(rows)

    def test_regression_denominator_is_explicit(self):
        rows=observations(True,False);metric=behavioral_metrics(rows)
        self.assertEqual(metric['retention_regression_rate'],1.)
        self.assertEqual(metric['repair_failure_rate'],0.)
        rows[1]['reference_passed']=False
        self.assertEqual(behavioral_metrics(rows)['retention_regression_rate'],0.)

    def test_quality_preservation_is_not_token_identity_or_tool_only(self):
        rows=observations()
        rows[1].update(format_applicable=False,parser_checked=False,parser_valid=False,text='A different valid wording')
        metrics=behavioral_metrics(rows)
        self.assertEqual(metrics['retention_regression_rate'],0.)
        self.assertEqual(metrics['format_failure_rate'],0.)
        self.assertEqual(metrics['format_applicable_observations'],1)


    def test_functional_limits_use_observed_magnitudes_and_missing_stays_unknown(self):
        rows=observations()
        for row in rows:row['functional_metrics']={'logit_rmse':.2,'logit_max_abs':1.,'kl_reference_to_candidate':.01}
        metrics=behavioral_metrics(rows)
        self.assertEqual(metrics['kl_reference_to_candidate_max'],.01)
        p=Policy((Objective('kl_reference_to_candidate_max'),),(Limit('kl_reference_to_candidate_max',upper=.005),))
        self.assertIsNone(select_growth({'x':10},{'x':rows},['r','old'],p)['selected'])
        del rows[0]['functional_metrics']
        self.assertNotIn('kl_reference_to_candidate_max',behavioral_metrics(rows))
