"""Source decisions are evidence-bound, route-specific and independent of namespace."""
from copy import deepcopy
import unittest
from artifacts.learning_material import key
from runtime.material_qualification import candidate_key, qualify, request_for, verification_key

IDENTITY={name:name+':test' for name in ('model_profile_fingerprint','tokenizer_fingerprint','template_fingerprint','capture_layout_revision')}
BINDING={'model_sha256':'test-model','architecture':'qwen2','layer':0,'operation':'ffn_residual','width':2}


def material(positive=False):
    roles=['conditioned'] if positive else ['baseline','conditioned','control']
    return {'id':'source-id','kind':'teaching_relation','source_id':'source','source_ref':'relation:one','source_catalogue':'catalogue',
        'scope':{'namespace_id':'one'},'group_key':'family','split':'unassigned','available_for_study':True,'issues':[],
        'model_identity':deepcopy(IDENTITY),'source_payload':{'host_approved':True,'status':'resolved','positive_only':positive,'task_fingerprint':'task'},
        'contexts':{role:{'source_ref':role,'payload':{'prompt':role,'tool_output_format':'dsl','tool_schema_source':'builtin_catalog'}} for role in roles},
        'verifier':{'oracle':'test-only'}}


def evidence(row):
    request=request_for(row,IDENTITY,BINDING)
    return {'verification_key':verification_key(request),'binding':deepcopy(BINDING),'reference_execution':True,
        'roles':{role:{'oracle_known':True,'intent_fields_match':role=='conditioned','parser_valid':True,'stop':'eog'} for role in request['contexts']}}


class MaterialQualificationTests(unittest.TestCase):
    def test_classification_override_does_not_claim_original_producer_attestation(self):
        row=material(True)
        row.update(source_class='natural_observation',source_class_basis='explicit host producer attestation')
        original=deepcopy(row)
        matching=qualify(row,IDENTITY,BINDING,evidence(row),source_class='natural_observation')
        changed=qualify(row,IDENTITY,BINDING,evidence(row),source_class='controlled_experiment')
        self.assertEqual(matching['source_class_basis'],'explicit host producer attestation')
        self.assertIn('classification override',changed['source_class_basis'])
        self.assertEqual(changed['source_class'],'controlled_experiment')
        self.assertEqual(changed['status'],matching['status'])
        self.assertEqual(changed['verification_key'],matching['verification_key'])
        self.assertNotEqual(changed['decision_key'],matching['decision_key'])
        self.assertEqual(row,original)

    def test_repair_approved_only_by_full_bound_contrast(self):
        row=material();result=qualify(row,IDENTITY,BINDING,evidence(row))
        self.assertEqual(result['status'],'approved');self.assertEqual(result['route'],'repair')
        self.assertFalse(result['training_ready']);self.assertEqual(result['producer_split'],'unassigned')
        self.assertEqual(result['source_class'],'unknown')
        self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'pending')

    def test_positive_does_not_require_failed_baseline_or_control(self):
        row=material(True);result=qualify(row,IDENTITY,BINDING,evidence(row))
        self.assertEqual(result['status'],'approved');self.assertEqual(result['route'],'positive')
        self.assertEqual(set(result['context_sha256']),{'conditioned'})

    def test_observed_failures_rejected_but_unknown_and_incomplete_wait(self):
        for role,field,value,status in [('baseline','intent_fields_match',True,'rejected'),
                ('conditioned','intent_fields_match',False,'rejected'),('control','intent_fields_match',True,'rejected'),
                ('baseline','parser_valid',False,'rejected'),('conditioned','oracle_known',False,'pending'),
                ('conditioned','stop','length','pending')]:
            row=material();receipt=evidence(row);receipt['roles'][role][field]=value
            self.assertEqual(qualify(row,IDENTITY,BINDING,receipt)['status'],status)

    def test_context_verifier_model_and_reference_bindings_cannot_be_substituted(self):
        row=material();receipt=evidence(row)
        changed=deepcopy(row);changed['contexts']['baseline']['payload']['prompt']='changed'
        self.assertEqual(qualify(changed,IDENTITY,BINDING,receipt)['status'],'rejected')
        changed=deepcopy(row);changed['verifier']={'other':True}
        self.assertEqual(qualify(changed,IDENTITY,BINDING,receipt)['status'],'rejected')
        for field in ('reference_execution','verification_key','binding'):
            changed=deepcopy(receipt);changed[field]=None
            self.assertEqual(qualify(row,IDENTITY,BINDING,changed)['status'],'rejected')
        changed=deepcopy(row);changed['model_identity']['tokenizer_fingerprint']='other'
        self.assertEqual(qualify(changed,IDENTITY,BINDING)['status'],'rejected')

    def test_incomplete_and_invalid_source_are_different(self):
        row=material();row['contexts'].pop('control')
        self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'pending')
        row=material();row['issues']=['blob_integrity_mismatch']
        self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'rejected')
        row=material();row['source_payload']['host_approved']=False
        self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'rejected')
        row=material();row['contexts']['control']=deepcopy(row['contexts']['baseline'])
        self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'rejected')

    def test_namespace_and_producer_partition_are_provenance(self):
        for namespace in ('one','two'):
            row=material(True);row['scope']['namespace_id']=namespace;row['split']='evaluation'
            result=qualify(row,IDENTITY,BINDING,evidence(row),source_class='controlled_experiment')
            self.assertEqual(result['status'],'approved');self.assertEqual(result['producer_split'],'evaluation')
            self.assertEqual(result['source_class'],'controlled_experiment')
            self.assertFalse(result['training_ready'])

    def test_model_bound_recapture_can_qualify_legacy_missing_identity(self):
        row=material(True);row['model_identity']={}
        self.assertEqual(qualify(row,IDENTITY,BINDING)['status'],'pending')
        self.assertEqual(qualify(row,IDENTITY,BINDING,evidence(row))['status'],'approved')

    def test_same_model_inputs_reuse_proof_across_namespaces_without_copying_origin_claims(self):
        row=material(True);receipt=evidence(row)
        other=deepcopy(row);other['source_ref']='another-resource';other['scope']['namespace_id']='another'
        self.assertNotEqual(candidate_key(row),candidate_key(other))
        result=qualify(other,IDENTITY,BINDING,receipt)
        self.assertEqual(result['status'],'approved');self.assertEqual(result['source_class'],'unknown')

    def test_gpu_fallback_and_precision_are_checked_by_native_adapter(self):
        from runtime.qualification_reference import validate_execution
        actual={'cache_type_k':'f16','cache_type_v':'f16','effective_n_gpu_layers':0}
        with self.assertRaises(ValueError):validate_execution(actual,{'gpu_layers':'auto','cache_type':'f16'})
        validate_execution(actual,{'gpu_layers':'0','cache_type':'f16'})
        actual['effective_n_gpu_layers']=24
        validate_execution(actual,{'gpu_layers':'auto','cache_type':'f16'})
        with self.assertRaises(ValueError):validate_execution(actual,{'gpu_layers':'auto','cache_type':'f32'})

    def test_typed_layer_and_text_material_are_not_silently_ffn_targets(self):
        for kind,route in [('text_sft','positive'),('text_dpo','repair'),('layer_input_positive','positive'),('layer_input_contrast','repair')]:
            row=material();row['kind']=kind
            result=qualify(row,IDENTITY,BINDING)
            self.assertEqual(result['route'],route);self.assertEqual(result['status'],'pending')
            self.assertFalse(result['training_ready'])


if __name__=='__main__':unittest.main()
