"""Host permission plus model assessment; never a semantic truth certificate."""
import math


def admit(record, payload, reader):
    if payload.get('schema') != 'learning-admission.v1' or payload.get('objective') != 'reference_imitation':
        raise ValueError('invalid_learning_admission_objective')
    source = reader.read(payload['source_decision_ref'])
    if source.get('kind') != 'learning_decision' or source.get('schema') != 'learning-decision.v1':
        raise ValueError('invalid_learning_admission_source')
    if any(source.get(name, '') != record['scope'][name] for name in record['scope']):
        raise ValueError('invalid_learning_admission_scope')
    record['source_execution'] = source.get('execution_identity', {})
    record['source_class'] = source.get('source_class', 'unknown')
    record['source_class_basis'] = 'original observation host attestation'
    if not source.get('task_fingerprint') or payload.get('task_fingerprint') != source['task_fingerprint']:
        raise ValueError('invalid_learning_task_binding')
    record['group_key'] = 'observed-task:' + source['task_fingerprint']
    record['split'] = payload.get('producer_split', 'unassigned')
    if record['split'] not in ('unassigned','train','discovery','calibration','evaluation','retention'):
        raise ValueError('invalid_learning_admission_partition')
    context = source['context']
    if context.get('tools') or source.get('replayable_text_input') is not True:
        record['issues'].append('typed_external_input_adapter_required')
    chat = {'messages': context['messages'], 'tool_output_format': 'dsl',
            'tool_presentation_prepared': True, 'response_contract': 'original_model_imitation'}
    for name in ('grammar','json_schema'):
        if context.get(name): chat[name] = context[name]
    record['contexts'] = {'conditioned': {'source_ref': payload['source_decision_ref'], 'payload': chat}}
    record['verifier'] = None
    record['requires'] = ['frozen_original_reference_capture', 'explicit_study_partition']
    output = source['output']
    if output.get('status') != 'completed' or output.get('stop') != 'eos' or not output.get('content'):
        record['issues'].append('incomplete_source_output')
    identity = record['source_execution']
    if identity.get('kind') not in ('base','alc') or not identity.get('model_sha256'):
        record['issues'].append('source_execution_identity_unknown')
    permission = payload.get('permission', {})
    assessment = payload.get('assessment', {})
    if assessment.get('source_ref') != payload['source_decision_ref']:
        raise ValueError('invalid_learning_assessment_binding')
    for score, threshold in (('confidence','min_confidence'),('reuse','min_reuse')):
        value = assessment.get(score); minimum = payload.get('thresholds',{}).get(threshold)
        if any(isinstance(v,bool) or not isinstance(v,(int,float)) or not math.isfinite(v) or not 0 <= v <= 1 for v in (value,minimum)):
            raise ValueError('invalid_learning_assessment_score')
        if value < minimum: record['issues'].append('assessment_below_threshold')
    if assessment.get('retain') is not True: record['issues'].append('model_not_recommended')
    if permission.get('mode') not in ('ask','always_train') or permission.get('state') != 'approved' or payload.get('status') != 'approved':
        record['issues'].append('training_permission_missing')
    if permission.get('mode') == 'ask' and permission.get('state') == 'approved':
        response = permission.get('response',{})
        if not permission.get('question_operation') or response.get('action') != 'accept' or response.get('content',{}).get('train') is not True:
            raise ValueError('invalid_learning_permission_response')
    if payload.get('semantic_verification') != 'model_assessed':
        raise ValueError('invalid_learning_assessment_provenance')
    record['source_approval'] = ('user_training_permission' if permission.get('mode')=='ask' else 'standing_training_permission') if permission.get('state')=='approved' and permission.get('mode') in ('ask','always_train') else 'training_permission_pending'
    record['available_for_study'] = not record['issues']
    return record
