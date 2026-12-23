"""Generic observations are auditable candidates, never implicit training data."""
import unittest
from artifacts.learning_material import resource_record
from runtime.material_qualification import qualify
from test_material_qualification import IDENTITY, BINDING, material, evidence

class Reader:
    def __init__(self, value): self.value = value
    def read(self, uri): return self.value

class IngressTests(unittest.TestCase):
    def test_generic_observation_preserves_identity_and_waits_for_typed_verification(self):
        value = {'kind':'learning_decision','schema':'learning-decision.v1','schema_version':1,
                 'status':'pending','source_class':'controlled_experiment',
                 'execution_identity':{'kind':'alc','alc_version':'v00000003'},'reference_execution':False}
        descriptor = {'uri':'resource://decision','purpose':'learning_decision','source_provider':'learning',
                      'source_tool':'learning_decision'}
        row = resource_record('test',descriptor,Reader(value))
        self.assertEqual(row['kind'],'decision_observation')
        self.assertEqual(row['source_payload']['execution_identity']['alc_version'],'v00000003')
        self.assertFalse(row['available_for_study'])
        decision = qualify(row,IDENTITY,BINDING)
        self.assertEqual(decision['status'],'pending')
        self.assertEqual(decision['reasons'],['typed_verification_required'])
        self.assertFalse(decision['training_ready'])
        descriptor['source_provider']='model'
        self.assertIn('invalid_learning_source_origin',resource_record('test',descriptor,Reader(value))['issues'])

    def test_adapted_source_requires_separate_matching_base_reference(self):
        row=material(True)
        execution={'kind':'alc','model_sha256':BINDING['model_sha256'],'alc_version':'v00000003'}
        row['source_payload']['source_execution']=dict(execution)
        pending=qualify(row,IDENTITY,BINDING)
        self.assertEqual(pending['status'],'pending')
        self.assertEqual(pending['reasons'],['bound_verification_missing'])
        approved=qualify(row,IDENTITY,BINDING,evidence(row))
        self.assertEqual(approved['status'],'approved')
        self.assertEqual(approved['source_execution'],execution)
        self.assertEqual(approved['reference_execution_kind'],'base')
        adapted_reference=evidence(row);adapted_reference['reference_execution']=False
        self.assertEqual(qualify(row,IDENTITY,BINDING,adapted_reference)['status'],'rejected')
        row['source_payload']['source_execution']['model_sha256']='another-model'
        self.assertEqual(qualify(row,IDENTITY,BINDING,evidence(row))['reasons'],['source_model_digest_mismatch'])

    def test_attempt_cannot_self_approve(self):
        value={'kind':'learning_attempt','schema':'learning-attempt.v1','schema_version':1,'status':'approved'}
        desc={'uri':'resource://attempt','purpose':'learning_attempt','source_provider':'learning','source_tool':'learning_attempt'}
        row=resource_record('test',desc,Reader(value))
        self.assertIn('invalid_learning_observation',row['issues'])
        self.assertFalse(row['available_for_study'])

if __name__=='__main__':unittest.main()
