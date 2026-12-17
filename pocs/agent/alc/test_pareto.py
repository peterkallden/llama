import copy
import json
from pathlib import Path
import tempfile
import unittest
from typing import Any
import numpy as np
from pareto import Candidate, Objective, Limit, Policy, analyze, policy_from_dict, policy_to_dict
from representation_evaluation import evaluate_batches, register_policy, registered_policy, verify_artifact, probe_geometric
from experiment import digest


class ParetoTests(unittest.TestCase):
    def setUp(self):
        self.objectives=(Objective('direct'),Objective('future'))
        self.rows=[Candidate('a',10,{'direct':1.,'future':9.}),Candidate('b',10,{'direct':9.,'future':1.}),
            Candidate('c',12,{'direct':2.,'future':2.}),Candidate('dominated',20,{'direct':3.,'future':3.}),
            Candidate('small',5,{'direct':10.,'future':10.}),Candidate('equal',12,{'direct':2.,'future':2.})]

    def test_front_keeps_tradeoffs_and_equal_points(self):
        value=analyze(self.rows,Policy(self.objectives))
        self.assertEqual(value['frontier'],['a','b','c','equal','small'])
        self.assertEqual(value['selected'],'small')
        self.assertEqual(analyze(list(reversed(self.rows)),Policy(self.objectives)),value)

    def test_smallest_with_inclusive_limits(self):
        policy=Policy(self.objectives,(Limit('direct',upper=2.),Limit('future',upper=2.)))
        value=analyze(self.rows,policy)
        self.assertEqual(value['feasible_frontier'],['c','equal'])
        self.assertEqual(value['smallest_feasible'],['c','equal'])
        self.assertEqual(value['selected'],'c')
        self.assertIn('direct above upper limit',value['rejected']['b'])

    def test_no_feasible_is_not_a_fallback(self):
        value=analyze(self.rows,Policy(self.objectives,(Limit('direct',upper=0.),)))
        self.assertIsNone(value['selected']);self.assertEqual(value['smallest_feasible'],[])
        self.assertIsNone(analyze([],Policy(self.objectives))['selected'])

    def test_nonobjective_constraint_can_remove_the_global_dominator(self):
        rows=[Candidate('bad_accuracy',1,{'error':.1,'accuracy':.1}),Candidate('feasible',2,{'error':.2,'accuracy':1.})]
        value=analyze(rows,Policy((Objective('error'),),(Limit('accuracy',lower=.9),)))
        self.assertEqual(value['frontier'],['bad_accuracy'])
        self.assertEqual(value['feasible_frontier'],['feasible']);self.assertEqual(value['selected'],'feasible')

    def test_missing_constraint_does_not_remove_a_known_pareto_point(self):
        rows=[Candidate('unknown_accuracy',1,{'error':.1}),Candidate('known',2,{'error':.2,'accuracy':1.})]
        value=analyze(rows,Policy((Objective('error'),),(Limit('accuracy',lower=.9),)))
        self.assertEqual(value['frontier'],['unknown_accuracy'])
        self.assertEqual(value['selected'],'known')
        self.assertEqual(value['rejected']['unknown_accuracy'],['missing metric: accuracy'])

    def test_only_explicit_same_size_priorities(self):
        rows=[Candidate('a',10,{'direct':1.,'future':2.}),Candidate('b',10,{'direct':2.,'future':1.})]
        self.assertEqual(analyze(rows,Policy(tuple(reversed(self.objectives))))['selected'],'a')
        value=analyze(rows,Policy(self.objectives,tie_break=(Objective('future'),)))
        self.assertEqual(value['selected'],'b');self.assertEqual(value['smallest_feasible'],['a','b'])

    def test_maximize_and_size_budget(self):
        rows=[Candidate('worse',4,{'score':.5}),Candidate('better',4,{'score':.8}),Candidate('large',8,{'score':1.})]
        value=analyze(rows,Policy((Objective('score','max'),),max_size=4))
        self.assertEqual(value['frontier'],['better','large']);self.assertEqual(value['selected'],'better')
        self.assertIn('size exceeds maximum',value['rejected']['large'])

    def test_large_integer_sizes_are_exact(self):
        rows=[Candidate('a_larger',2**60+1,{}),Candidate('z_smaller',2**60,{})]
        self.assertEqual(analyze(rows,Policy(()))['frontier'],['z_smaller'])
        self.assertEqual(analyze([Candidate('zero',0,{})],Policy(()))['selected'],'zero')

    def test_missing_metric_does_not_become_zero(self):
        value=analyze([Candidate('missing',1,{'direct':0.}),Candidate('complete',2,{'direct':1.,'future':1.})],Policy(self.objectives))
        self.assertEqual(value['selected'],'complete');self.assertEqual(value['rejected']['missing'],['missing metric: future'])

    def test_invalid_values_and_ambiguous_ids(self):
        bad_values: list[Any] = [float('nan'),float('inf'),True,'0',10**400]
        for value in bad_values:
            with self.subTest(value=str(value)[:20]),self.assertRaises(ValueError):
                analyze([Candidate('x',1,{'direct':value})],Policy((Objective('direct'),)))
        bad_sizes: list[Any] = [-1,1.2,True]
        for size in bad_sizes:
            with self.assertRaises(ValueError):analyze([Candidate('x',size,{})],Policy(()))
        with self.assertRaises(ValueError):analyze([self.rows[0],self.rows[0]],Policy(self.objectives))
        for policy in (Policy((Objective('x','unknown'),)),Policy((Objective('x'),Objective('x'))),
                       Policy((),(Limit('x'),)),Policy((),(Limit('x',lower=2.,upper=1.),)),Policy((),(Limit('x',upper=float('nan')),))):
            with self.assertRaises(ValueError):analyze([],policy)

    def test_policy_roundtrip_and_unknown_fields(self):
        policy=Policy(self.objectives,(Limit('direct',lower=0.,upper=2.),),(Objective('future'),),100)
        self.assertEqual(policy_from_dict(policy_to_dict(policy)),policy)
        value=policy_to_dict(policy);value['typo_limit']=1
        with self.assertRaises(ValueError):policy_from_dict(value)
        with self.assertRaises(ValueError):policy_from_dict({'schema':'alc-pareto-policy.v1'})


def measured_batch(identifier='small',size=16,horizon=3):
    report={'probe_manifest':{'horizon':horizon,'arm_names':['identity','candidate'],'model_sha256':'model','patch_layer':1},
        'execution_metadata':{'cache_type_k':'f16'},'reference_tasks':{'case':{'split':'evaluation','expected_choice':0}},'comparisons':[]}
    for arm in ('identity','candidate'):
        for step in range(horizon+1):
            report['comparisons'].append({'scenario':'case','split':'evaluation','arm':arm,'step':step,
                'reference_top1':2,'reference_choice':0,'candidate_choice':0,
                'kl_reference_to_candidate':0. if arm=='identity' else .01*(step+1),'logit_max_abs':0. if arm=='identity' else .2})
    return {'scope':'numeric_scope','report':report,'artifacts':{'candidate':{'candidate_id':identifier,'sha256':'artifact','parameter_bytes':size}}}


class RepresentationEvaluationTests(unittest.TestCase):
    def test_actual_frame_aggregation_and_front_only(self):
        result=evaluate_batches([measured_batch()])['groups']['numeric_scope']
        metric=result['candidates']['small']['metrics']
        self.assertAlmostEqual(metric['endpoint_kl'],.01);self.assertAlmostEqual(metric['continuation_kl'],.03)
        self.assertAlmostEqual(metric['continuation_kl_max'],.03);self.assertAlmostEqual(metric['continuation_kl_step_max'],.04);self.assertEqual(metric['choice_accuracy'],1.)
        self.assertIsNone(result['selected']);self.assertFalse(result['selection_requested'])
        self.assertEqual(result['excluded_arms'],['identity'])

    def test_configured_choice_and_equivalent_artifact_aliases(self):
        first=measured_batch('r4');second=measured_batch('r8')
        value=evaluate_batches([first,second],Policy((Objective('endpoint_kl'),),(Limit('endpoint_kl',upper=.01),)))['groups']['numeric_scope']
        self.assertEqual(value['selected'],'r4');self.assertEqual(value['candidates']['r4']['aliases'],['r4','r8'])
        second['report']['comparisons'][-1]['kl_reference_to_candidate']=.5
        with self.assertRaisesRegex(ValueError,'inconsistent'):evaluate_batches([first,second])

    def test_batches_do_not_mix_execution_or_contexts(self):
        first=measured_batch();second=copy.deepcopy(first);second['report']['execution_metadata']['cache_type_k']='f32'
        with self.assertRaisesRegex(ValueError,'incomparable'):evaluate_batches([first,second])
        second['scope']='other_model'
        self.assertEqual(set(evaluate_batches([first,second])['groups']),{'numeric_scope','other_model'})

    def test_no_unmeasured_future_error_or_incomplete_rows(self):
        batch=measured_batch(horizon=0)
        value=evaluate_batches([batch])['groups']['numeric_scope'];self.assertEqual(value['frontier'],[])
        self.assertIn('missing metric: continuation_kl',value['rejected']['small'])
        policy=Policy((Objective('endpoint_kl'),),(Limit('endpoint_kl',upper=.02),))
        self.assertEqual(evaluate_batches([batch],policy)['groups']['numeric_scope']['selected'],'small')
        batch=measured_batch();batch['report']['comparisons'].pop()
        with self.assertRaisesRegex(ValueError,'incomplete'):evaluate_batches([batch])

    def test_geometric_error_uses_applied_float32_states(self):
        with tempfile.TemporaryDirectory() as name:
            path=Path(name)/'probes.jsonl'
            path.write_text(json.dumps({'schema':'numeric'})+'\n'+json.dumps({'scenario':'case','reference_after':[1.],
                'arms':[{'name':'candidate','values':[1.+1e-10]}]})+'\n')
            value=probe_geometric(path,['candidate'])
            self.assertEqual(value['candidate'][0]['residual_mse'],0.)

    def test_dataset_identity_and_reference_identity_are_required(self):
        first=measured_batch();second=copy.deepcopy(first)
        first['data_key']='set_a';second['data_key']='set_b'
        with self.assertRaisesRegex(ValueError,'incomparable'):evaluate_batches([first,second])
        first['report']['comparisons'][0]['kl_reference_to_candidate']=.1
        with self.assertRaisesRegex(ValueError,'reference execution'):evaluate_batches([first])

    def test_policy_snapshot_and_parameter_bytes(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);source=root/'input.json'
            source.write_text(json.dumps(policy_to_dict(Policy((Objective('error'),),(Limit('error',upper=.1),)))))
            binding=register_policy(root,source)
            self.assertEqual(registered_policy(root,binding).limits[0].upper,.1)
            (root/'selection-policy.json').write_text('{}')
            with self.assertRaisesRegex(ValueError,'changed'):registered_policy(root,binding)
            path=root/'numeric.npz';np.savez(path,weights=np.ones(4,dtype=np.float32))
            artifact={'path':str(path),'sha256':digest(path),'parameter_bytes':16}
            verify_artifact(artifact);artifact['parameter_bytes']=path.stat().st_size
            with self.assertRaisesRegex(ValueError,'size differs'):verify_artifact(artifact)


if __name__=='__main__':unittest.main()
