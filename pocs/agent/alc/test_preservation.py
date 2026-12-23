"""Preservation eligibility, version binding and proof rehydration; numerical fixtures only."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import sys
try:
    import numpy as np
except ImportError:
    sys.exit(77)
from artifacts.learning_material import key
from artifacts.predictors import predictor_identity
from artifacts.provenance import write,digest
from evaluation.preservation import policy,reference,entry,receipt,verify_receipt,verify_transition
from evaluation.growth_selection import select_growth
from learning.preservation import PreservationGuard
from learning.repair_stream import run_repair_stream
from runtime.repair_session import restore_preserved,preserve_sources
from test_growth_selection import observations,policy as acceptance_policy
from test_repair_stream import setup
from test_learning_cycle import fixture,NumericalEvaluator
from runtime.learning_cycle import tick
from test_continual import observation


def subject(identity='learned'):
    return {'id':identity,'task_key':identity,'family':'family-'+identity,'split':'train',
        'source_class':'controlled_experiment','source_refs':['fixture://'+identity]}


def verdict(s,passed=True,known=True):
    return {'case_id':s['id'],'split':s['split'],'known':known,'passed':passed,
            'measurement_kind':'observed_behavior'}


def registry(s,p):
    return {'schema':'alc-preservation-registry.v1','cases':[entry(s,predictor_identity(p),verdict(s))],
            'unresolved_legacy':[]}


class PreservationTests(unittest.TestCase):
    def test_strict_gate_keeps_larger_candidate_despite_equal_calibration(self):
        scope=[reference(subject())];small=receipt('small',scope,{scope[0]['case_key']:{'known':True,'passed':False}})
        large=receipt('large',scope,{scope[0]['case_key']:{'known':True,'passed':True}})
        result=select_growth({'small':10,'large':20},{'small':observations(),'large':observations()},
            ['r','old'],acceptance_policy(),eligibility={'small':small,'large':large})
        self.assertEqual(result['selected'],'large');self.assertIn('small',result['rejected'])
        self.assertNotIn('small',result['feasible_frontier'])

    def test_missing_and_unknown_reduce_coverage_instead_of_becoming_successes(self):
        scope=[reference(subject('one')),reference(subject('two'))]
        one=scope[0]['case_key'];r=receipt('p',scope,{one:{'known':True,'passed':True}})
        self.assertFalse(r['accepted']);self.assertEqual(r['coverage'],.5);self.assertEqual(len(r['unknown_case_keys']),1)
        relaxed=receipt('p',scope,{one:{'known':True,'passed':True}},
            {'max_unknown':1,'min_coverage':.5})
        self.assertTrue(relaxed['accepted'])
        relaxed=receipt('p',scope,{one:{'known':True,'passed':True}},{'max_unknown':1})
        self.assertFalse(relaxed['accepted'])

    def test_explicit_loss_budget_and_scope_budget(self):
        item=reference(subject());scope=[item];bad={item['case_key']:{'known':True,'passed':False}}
        self.assertTrue(receipt('p',scope,bad,{'max_lost':1})['accepted'])
        scope.append(reference(subject('two')))
        self.assertFalse(receipt('p',scope,{}, {'max_cases':1,'max_unknown':2,'min_coverage':0.})['accepted'])

    def test_receipt_binds_representation_scope_and_limits(self):
        scope=[reference(subject())];r=receipt('p',scope,{scope[0]['case_key']:{'known':True,'passed':True}})
        verify_receipt(r,'p')
        with self.assertRaises(ValueError):verify_receipt(r,'other')
        for field,value in [('accepted',False),('scope_sha256','changed'),('policy',policy({'max_lost':1}))]:
            wrong=copy.deepcopy(r);wrong[field]=value
            with self.assertRaises(ValueError):verify_receipt(wrong,'p')
        with self.assertRaises(ValueError):entry(subject(),'p',{'known':False,'passed':True})
        for invalid in ({'max_lost':True},{'max_unknown':-1},{'min_coverage':float('nan')},{'max_cases':0},{'unknown':0}):
            with self.assertRaises(ValueError):policy(invalid)

    def test_candidate_success_is_measured_before_compression_selection(self):
        p,*_=setup();s=subject();large={k:v.copy() for k,v in p.items()};large['encoder'][:]=1.
        variants={'adaptive/small':{'parameters':p,'consolidation':{'test':True}},
            'adaptive/large':{'parameters':large},'fixed/parent':{'parameters':p}}
        guard=PreservationGuard({})
        def evaluate(models,subjects,phase):
            self.assertEqual(phase,'training_diagnostic')
            return {name:[verdict(row,passed=bool(model['encoder'].sum())) for row in subjects] for name,model in models.items()}
        gates=guard.assess(variants,{'adaptive':['adaptive/small','adaptive/large'],'fixed':['fixed/parent']},[s],evaluate)
        self.assertFalse(gates['adaptive']['adaptive/small']['accepted']);self.assertTrue(gates['adaptive']['adaptive/large']['accepted'])
        guard.accept('adaptive','adaptive/large');saved=guard.registry()
        self.assertEqual(len(saved['cases']),1)
        self.assertEqual(saved['cases'][0]['registration']['representation_identity'],predictor_identity(large))

    def test_registered_source_missing_from_adapter_is_unknown_not_evicted(self):
        p,*_=setup();s=subject();saved=registry(s,p)
        guard=PreservationGuard({}, {'preservation':saved})
        gates=guard.assess({'adaptive/parent':{'parameters':p}}, {'adaptive':['adaptive/parent']},[],lambda *a:self.fail('no resolvable inputs'))
        r=gates['adaptive']['adaptive/parent'];self.assertFalse(r['accepted']);self.assertEqual(r['known_cases'],0)
        self.assertEqual(guard.registry()['cases'],saved['cases'])

    def test_legacy_replay_has_explicit_unknown_protection(self):
        p,b,s,c=setup();legacy={'observations':[s[0]['pair']],'seen':1,'rng_state':np.random.default_rng(1).bit_generator.state}
        guard=PreservationGuard({},legacy)
        r=guard.assess({'adaptive/parent':{'parameters':p}}, {'adaptive':['adaptive/parent']},[],lambda *a:None)['adaptive']['adaptive/parent']
        self.assertFalse(r['accepted']);self.assertEqual(len(r['unknown_case_keys']),1)
        self.assertEqual(len(guard.registry()['unresolved_legacy']),1)

    def test_mutation_forecast_and_budget_overflow_cannot_pass(self):
        p,*_=setup();s=subject();models={'adaptive/parent':{'parameters':p}}
        guard=PreservationGuard({})
        def mutate(models,subjects,phase):
            next(iter(models.values()))['encoder'][:]=3
            return {n:[verdict(s)] for n in models}
        with self.assertRaisesRegex(ValueError,'mutated'):guard.assess(models,{'adaptive':['adaptive/parent']},[s],mutate)
        guard=PreservationGuard({})
        def forecast(models,subjects,phase):return {n:[{**verdict(s),'measurement_kind':'estimated'}] for n in models}
        with self.assertRaises(ValueError):guard.assess(models,{'adaptive':['adaptive/parent']},[s],forecast)
        guard=PreservationGuard({'max_cases':1})
        r=guard.assess(models,{'adaptive':['adaptive/parent']},[s,subject('two')],lambda *a:self.fail('over budget'))['adaptive']['adaptive/parent']
        self.assertFalse(r['accepted']);self.assertEqual(r['declared_cases'],2)

    def test_transition_cannot_drop_protected_registry_or_reuse_an_old_receipt(self):
        p,*_=setup();s=subject();reg=registry(s,p);item=reg['cases'][0];identity=predictor_identity(p)
        r=receipt(identity,[item],{item['case_key']:{'known':True,'passed':True}})
        verify_transition({'preservation':reg},{'preservation':reg},r,identity)
        with self.assertRaisesRegex(ValueError,'disappeared'):
            verify_transition({'preservation':reg},{},r,identity)
        with self.assertRaises(ValueError):verify_transition({'preservation':reg},{'preservation':reg},r,'changed')

    def test_stream_gate_runs_before_selection_and_never_uses_final_cases(self):
        p,b,s,c=setup();c['preservation']={};events=[];saved=[]
        def evaluate(models,subjects,phase):
            events.append((phase,[row['split'] for row in subjects]))
            if phase=='calibration':return {n:observations() for n in models}
            if phase=='training_diagnostic':return {n:[verdict(row) for row in subjects] for n in models}
            self.assertEqual(len(saved),4)
            return {n:[{'case_id':'final','split':'evaluation'}] for n in models}
        result=run_repair_stream(p,s,[['first'],['second']],[],b,c,acceptance_policy(),evaluate,lambda *a:saved.append(a))
        self.assertEqual([v[0] for v in events],['calibration','training_diagnostic','calibration','training_diagnostic','evaluation'])
        self.assertTrue(all(split=='train' for phase,splits in events if phase=='training_diagnostic' for split in splits))
        self.assertEqual(len(result['repair_replay']['preservation']['cases']),2)
        for update in result['updates']:
            selected=update['selection']['adaptive']['selected']
            self.assertTrue(update['selection']['adaptive']['preservation'][selected]['accepted'])

    def test_host_restores_protected_cases_through_original_admission(self):
        p,*_=setup();s=subject();s['qualification_run']='/proof';reg=registry(s,p)
        data={'subjects':[],'config':{'requirements':{'split_unit':'task'}}}
        seen=[]
        def admit(data,binding,folder):
            seen.append(copy.deepcopy(data));return copy.deepcopy(data['subjects']),{'adapter':'existing'},[],{}
        with tempfile.TemporaryDirectory() as name:
            restored,adapters,_,errors=restore_preserved({'preservation':reg},data,{},Path(name),admit)
            self.assertEqual(len(restored),1);self.assertEqual(len(seen),1);self.assertEqual(errors,[])
            self.assertTrue(restored[0]['id'].startswith('preserved-'));self.assertEqual(adapters,{'adapter':'existing'})
            self.assertEqual(reference(restored[0])['source_sha256'],reg['cases'][0]['source_sha256'])

    def test_changed_proof_is_retained_as_unavailable_and_partition_leak_is_rejected(self):
        p,*_=setup();s=subject();data={'subjects':[],'config':{'requirements':{'split_unit':'task'}}}
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);proof=root/'proof';proof.write_text('old')
            s['_preservation_bindings']={str(proof):digest(proof)};reg=registry(s,p);proof.write_text('changed')
            rows,_,_,errors=restore_preserved({'preservation':reg},data,{},root,lambda *a:self.fail('changed proof'))
            self.assertFalse(rows);self.assertEqual(len(errors),1)
            data['subjects']=[{**subject(),'split':'evaluation'}]
            with self.assertRaisesRegex(ValueError,'held-out'):restore_preserved({'preservation':reg},data,{},root,lambda *a:None)

    def test_stream_keeps_higher_rank_when_pruned_map_loses_a_learned_function(self):
        from numerics.refactor import refactor_latent_basis
        from artifacts.predictors import predict
        p,b,s,c=setup();c['preservation']={}
        p={k:v.copy() for k,v in p.items()}
        p['encoder']=np.array([[1.,0.],[0.,.1],[0.,0.]],np.float32);p['decoder']=np.eye(2,dtype=np.float32)
        e,d,_=refactor_latent_basis(p['encoder'],p['decoder'],1);small={**p,'encoder':e,'decoder':d}
        saved=[]
        def variants(*args,**kwargs):return {'parent':{'parameters':p,'fit':None},'fixed':{'parameters':small,'fit':None}}
        def evaluate(models,subjects,phase):
            if phase=='calibration':return {n:observations() for n in models}
            if phase=='training_diagnostic':return {n:[verdict(row,bool(np.linalg.norm(predict(model,[0.,1.])-[0.,.1])<1e-6)) for row in subjects] for n,model in models.items()}
            return {n:[{'case_id':'final','split':'evaluation'}] for n in models}
        with patch('learning.repair_stream.stream_candidates',side_effect=variants):
            result=run_repair_stream(p,s,[['first'],['second']],[],b,c,acceptance_policy(),evaluate,lambda name,p,meta:saved.append(copy.deepcopy(p)))
        for update in result['updates']:
            self.assertEqual(update['selection']['adaptive']['selected'],'adaptive/parent')
            self.assertIn('adaptive/fixed',update['selection']['adaptive']['rejected'])
        self.assertTrue(all(len(p['decoder'])==2 for p in saved))

    def test_restoration_reuses_native_proof_admission_without_copying_targets(self):
        from test_repair_session import RepairSessionTests
        from runtime.repair_session import admit_subjects
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);fixture=RepairSessionTests();data,binding,reference_capture,evidence=fixture.data(root)
            subjects,_,_,inputs=fixture.admit(root,data,binding,reference_capture,evidence)
            preserve_sources(subjects,data,inputs)
            item=entry(subjects[0],'model-version',verdict(subjects[0]))
            self.assertNotIn('pair',item['subject']);self.assertNotIn('case',item['subject'])
            new_job={'subjects':[],'config':{'requirements':{'split_unit':'task'}}}
            with patch('runtime.repair_session.verify_run',return_value=evidence) as verify,patch('runtime.repair_session.read_reference_capture',return_value=reference_capture):
                rows,adapters,_,errors=restore_preserved({'preservation':{'schema':'alc-preservation-registry.v1','cases':[item]}},new_job,binding,root,admit_subjects)
            self.assertFalse(errors);self.assertEqual(verify.call_count,1)
            self.assertEqual(len(rows),1);self.assertIn(rows[0]['id'],adapters)
            self.assertEqual(rows[0]['case'],subjects[0]['case'])
            self.assertEqual(reference(rows[0])['source_sha256'],item['source_sha256'])

    def test_background_version_binds_guard_and_reference_update_cannot_bypass_it(self):
        with tempfile.TemporaryDirectory() as name:
            learner,cycle,job,runner,_=fixture(Path(name),False)
            data=json.loads(job.read_text());data['config']['consolidation']={'ranks':[1,2],'methods':['algebraic']};write(job,data)
            result=tick(cycle,runner);record=next(iter(result['jobs'].values()));self.assertEqual(record['status'],'prepared')
            _,manifest,replay=learner._version(learner.store.state(),record['version'])
            guard=manifest['diagnostics']['validation']['preservation'];self.assertTrue(guard['accepted'])
            self.assertGreater(len(replay['repairs']['preservation']['cases']),0)
            learner.publish(record['version']);active=learner.status()['current']
            row=observation('reference-after-protection',[.2,.3],[0.,0.])
            row['source']={'kind':'original_reference',**learner.status()['config']['binding']}
            learner.observe([row]);next_version=learner.prepare_update()
            _,next_manifest,_=learner._version(learner.store.state(),next_version)
            self.assertTrue(next_manifest['diagnostics']['requires_preservation_validation'])
            with self.assertRaisesRegex(ValueError,'preservation receipt'):learner.publish(next_version)
            self.assertEqual(learner.status()['current'],active)


if __name__=='__main__':unittest.main()
