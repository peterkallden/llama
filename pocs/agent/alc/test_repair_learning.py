"""Source binding, group isolation and actual negative/positive admission."""
import copy
import unittest
import numpy as np
from artifacts.learning_material import key
from artifacts.captures import ReferenceCapture
from runtime.repair_learning import prepare_repairs,verified_pairs,fit_repairs,training_corrections,retention_cases,positive_target_errors
import test_positive_state as fixtures


class RepairLearningTests(unittest.TestCase):
    def fixture(self):
        p,b,_=fixtures.PositiveStateTests().fixture()
        row={'id':'m','kind':'teaching_relation','source_id':'source','source_ref':'ref','scope':{'namespace_id':'any'},'group_key':'family',
            'split':'unassigned','available_for_study':True,'source_payload':{'host_approved':True,'status':'resolved'},'verifier':{'source':'verifier'},
            'contexts':{role:{'payload':{'prompt':role}} for role in ('baseline','conditioned','control')}}
        plan={'partitions':{'family':'train'},'relations':[{'material_id':'m',
            'source_context_sha256':{role:key(value['payload']) for role,value in row['contexts'].items()},
            'chats':{role:{'prompt':role,'tool_output_format':'dsl','tool_schema_source':'builtin_catalog'} for role in row['contexts']}}]}
        cases,links=prepare_repairs([row],plan)
        records={c['scenario']:{'row':{'before':[1.,0.],'split':'train'},'state':np.array([2.,0.])} for c in cases}
        records[links[0]['roles']['conditioned']]['state']=np.array([2.,1.])
        reference=ReferenceCapture({'width':2,'architecture':'qwen2','layers':[0]},records)
        scores={s:{'stop':'eog','parser_valid':True,'oracle_known':True,'intent_fields_match':role=='conditioned'} for role,s in links[0]['roles'].items()}
        return p,b,row,plan,links,reference,scores

    def test_verified_pair_reaches_existing_trainer_and_namespace_is_provenance(self):
        p,b,row,plan,links,ref,scores=self.fixture()
        pairs,rejected=verified_pairs(links,ref,scores,b,'capture','receipts')
        self.assertEqual(len(pairs),1);self.assertFalse(rejected)
        _,metrics=fit_repairs(p,pairs,[],b,.02);self.assertEqual(metrics['contrast_targets'],1)
        np.testing.assert_array_equal(training_corrections(pairs),[[0.,1.]])
        row['scope']['namespace_id']='another';self.assertEqual(len(prepare_repairs([row],plan)[1]),1)

    def test_positive_flag_or_unknown_is_not_verified_repair(self):
        for role,field,value in [('baseline','intent_fields_match',True),('conditioned','intent_fields_match',False),
                ('control','intent_fields_match',True),('baseline','oracle_known',False),('conditioned','stop','length')]:
            _,b,_,_,links,ref,scores=self.fixture();scores[links[0]['roles'][role]][field]=value
            pairs,rejected=verified_pairs(links,ref,scores,b,'capture','receipts');self.assertFalse(pairs);self.assertEqual(len(rejected),1)

    def test_source_and_producer_partition_cannot_be_overwritten(self):
        for field,value in [('split','evaluation'),('available_for_study',False)]:
            _,_,row,plan,_,_,_=self.fixture();row[field]=value
            with self.assertRaises(ValueError):prepare_repairs([row],plan)
        _,_,row,plan,_,_,_=self.fixture();row['contexts']['baseline']['payload']['prompt']='changed'
        with self.assertRaises(ValueError):prepare_repairs([row],plan)
        _,_,row,plan,_,_,_=self.fixture();plan['relations'][0]['chats']['baseline']['tool_output_format']='json'
        with self.assertRaises(ValueError):prepare_repairs([row],plan)

    def test_held_out_and_incompatible_boundaries_never_enter_learning(self):
        _,b,_,_,links,ref,scores=self.fixture();held=copy.deepcopy(links);held[0]['split']='evaluation'
        self.assertEqual(verified_pairs(held,ref,scores,b,'capture','receipts')[0],[])
        ref.manifest['architecture']='different'
        with self.assertRaises(ValueError):verified_pairs(links,ref,scores,b,'capture','receipts')
        p,b,_,_,links,ref,scores=self.fixture();pairs,_=verified_pairs(links,ref,scores,b,'capture','receipts');pairs[0]['partition']='evaluation'
        with self.assertRaises(ValueError):fit_repairs(p,pairs,[],b,.02)
        with self.assertRaises(ValueError):training_corrections(pairs)

    def test_missing_repair_proof_and_nonreference_replay_rejected(self):
        p,b,_,_,links,ref,scores=self.fixture();pairs,_=verified_pairs(links,ref,scores,b,'capture','receipts')
        bad=copy.deepcopy(pairs);bad[0]['repair_evidence']['baseline_passed']=True
        with self.assertRaises(ValueError):fit_repairs(p,bad,[],b,.02)
        replay={'id':'r','source':{'kind':'verified_repair_state',**b},'before':[1.,0.],'after':[2.,0.]}
        with self.assertRaises(ValueError):fit_repairs(p,pairs,[replay],b,.02)

    def test_old_family_retention_is_explicit_and_never_new_family_evidence(self):
        cases={'old':{'scenario':'old','split':'train','chat':{'prompt':'old'},'sources':[{'group':'trained-family'}]},
            'held':{'scenario':'held','split':'evaluation','chat':{'prompt':'held'},'sources':[{'group':'held-family'}]}}
        plan={'partitions':{'trained-family':'train','held-family':'evaluation'},'retention_scenarios':['held'],'retention_revisit_scenarios':['old']}
        rows=retention_cases(cases,plan)
        self.assertEqual([r['retention_scope'] for r in rows],['source_family_held_out','historical_revisit'])
        self.assertTrue(all(r['split']=='evaluation' for r in rows));self.assertEqual(rows[1]['prior_split'],'train')
        self.assertEqual(cases['old']['split'],'train')
        plan['retention_scenarios']=['old'];plan['retention_revisit_scenarios']=[]
        with self.assertRaises(ValueError):retention_cases(cases,plan)

    def test_positive_target_growth_does_not_preserve_parent_approximation_error(self):
        from artifacts.predictors import predict
        from numerics.growth import grow_compact
        p,b,_,_,links,ref,scores=self.fixture()
        p['encoder'][-1,0]=.5
        ref.records[links[0]['roles']['baseline']]['state']=np.array([5.,0.])
        ref.records[links[0]['roles']['conditioned']]['state']=np.array([6.,1.])
        pairs,_=verified_pairs(links,ref,scores,b,'capture','receipts')
        errors=positive_target_errors(p,pairs)
        np.testing.assert_array_equal(errors,[[4.5,1.]])
        expanded,_=grow_compact(p,errors,1,1000)
        contrast,_=fit_repairs(expanded,pairs,[],b,.02)
        absolute,_=fit_repairs(expanded,pairs,[],b,.02,'positive_state')
        x=pairs[0]['base_before'];target=np.array([6.,1.])
        contrast_error=np.mean((np.array(x)+predict(contrast,x)-target)**2)
        absolute_error=np.mean((np.array(x)+predict(absolute,x)-target)**2)
        self.assertLess(absolute_error,contrast_error/100)
        with self.assertRaises(ValueError):fit_repairs(expanded,pairs,[],b,.02,'unknown')
