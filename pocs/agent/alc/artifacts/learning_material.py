"""Typed staging records; source approval never changes an ALC training objective."""
import hashlib
import json
import math
from collections import Counter

KINDS = {'learning_admission':'learning_admission', 'learning_decision':'decision_observation', 'learning_attempt':'improvement_attempt', 'flydelta_verified_execution':'verified_execution', 'flydelta_observed_recovery':'observed_recovery', 'flydelta_teaching_relation': 'teaching_relation',
         'flydelta_concept_trajectory': 'layer_input_contrast',
         'flydelta_positive_capture': 'layer_input_positive'}


def canonical(value):
    return json.dumps(value, sort_keys=True, ensure_ascii=False, allow_nan=False, separators=(',', ':'))


def key(value):
    return hashlib.sha256(canonical(value).encode()).hexdigest()


def nonempty(value):
    return isinstance(value, str) and bool(value.strip())


def vectors(payload, names):
    rows = [payload.get(name) for name in names]
    return all(isinstance(row, list) and row and len(row) == len(rows[0]) and
        all(type(v) in (int, float) and math.isfinite(v) for v in row) for row in rows)


def base_record(source_id, source_ref, kind, payload, scope=None):
    return {'schema': 'alc-learning-material.v1', 'id': key([source_id, source_ref]),
        'source_id': source_id, 'source_ref': source_ref, 'kind': kind,
        'scope': scope or {}, 'source_payload': payload, 'split': 'unassigned',
        'group_key': payload.get('split_group_key') or payload.get('teaching_key') or payload.get('behavior_key') or source_ref,
        'source_approval': 'unspecified', 'available_for_study': False, 'issues': [],
        'residual_training_ready': False, 'requires': ['explicit_objective_and_partition'],
        'model_identity': {field: payload.get(field, '') for field in
            ('model_profile_fingerprint', 'tokenizer_fingerprint', 'template_fingerprint', 'capture_layout_revision')}}


def offline_records(source_id, manifest, rows):
    output = []
    for payload in rows:
        objective = manifest['objective']; split = payload.get('split')
        if split not in ('train', 'validation', 'test'): raise ValueError('unsupported producer partition')
        fields = ('input', 'target') if objective == 'sft' else ('prompt', 'chosen', 'rejected')
        if not all(nonempty(payload.get(field)) for field in fields): raise ValueError('incomplete text learning example')
        redaction = payload.get('redaction', {})
        if redaction.get('policy_id') != manifest.get('redaction_policy_id') or not nonempty(redaction.get('method')) or redaction.get('status') not in ('caller_asserted', 'policy_checked'):
            raise ValueError('offline redaction attestation mismatch')
        if not nonempty(payload.get('source')) or not payload.get('transaction_ids'):
            raise ValueError('offline example lacks source lineage')
        record = base_record(source_id, payload['candidate_id'], 'text_' + objective, payload)
        record.update(split=split, source_approval='producer_declared_approved_corpus', available_for_study=True,
            content={field: payload[field] for field in fields}, source_objective=objective,
            requires=['original_reference_ffn_capture_or_explicit_semantic_objective'])
        if payload['candidate_id'] in manifest.get('held_out_candidate_ids', []): raise ValueError('held-out corpus exclusion violated')
        output.append(record)
    return output


def context_payload(value):
    if nonempty(value.get('prompt')): return True
    messages = value.get('messages')
    return isinstance(messages, list) and bool(messages) and all(isinstance(row, dict) and nonempty(row.get('role')) and
        (isinstance(row.get('content'), (str, list)) or isinstance(row.get('tool_calls'), list)) for row in messages)


def resource_record(source_id, descriptor, reader):
    kind = KINDS[descriptor['purpose']]
    scope = {name: descriptor.get(name, '') for name in ('namespace_id', 'project_id', 'session_id', 'turn_id')}
    record = base_record(source_id, descriptor['uri'], kind, {}, scope)
    try:
        payload = reader.read(descriptor['uri'])
        if payload.get('kind') != descriptor['purpose']: raise ValueError('resource_kind_mismatch')
        if type(payload.get('schema_version')) is not int or payload.get('schema_version') not in (1, 2): raise ValueError('unsupported_material_schema')
        record = base_record(source_id, descriptor['uri'], kind, payload, scope)
        if kind == 'learning_admission':
            if descriptor.get('source_provider') != 'learning' or descriptor.get('source_tool') != 'learning_admission':
                raise ValueError('invalid_learning_admission_origin')
            from .learning_admission import admit
            return admit(record, payload, reader)
        if kind in ('decision_observation', 'improvement_attempt'):
            if descriptor.get('source_provider') != 'learning' or descriptor.get('source_tool') != descriptor['purpose']:
                raise ValueError('invalid_learning_source_origin')
            expected = 'learning-decision.v1' if kind == 'decision_observation' else 'learning-attempt.v1'
            if payload.get('schema') != expected or payload.get('status') != 'pending':
                raise ValueError('invalid_learning_observation')
            record.update(source_class=payload.get('source_class', 'unknown'),
                          source_class_basis='explicit host producer attestation')
            record['issues'] = ['typed_verification_required']
            if kind == 'decision_observation' and payload.get('execution_identity', {}).get('kind', 'unknown') == 'unknown':
                record['issues'].append('execution_identity_unknown')
            return record

        if kind in ('verified_execution','observed_recovery') and (descriptor.get('source_provider')!='flydelta' or descriptor.get('source_tool')!=descriptor['purpose']):
            record['issues'].append('invalid_live_source_origin')
        metadata=payload.get('learning_source')
        if metadata is not None:
            if (not isinstance(metadata,dict) or metadata.get('schema')!='flydelta-learning-source.v1' or
                    metadata.get('producer_split') not in ('unassigned','discovery','train','calibration','evaluation','retention') or
                    metadata.get('source_class') not in ('unknown','natural_observation','controlled_experiment') or
                    not nonempty(metadata.get('family')) or metadata.get('task_key')!=payload.get('task_fingerprint')):
                raise ValueError('invalid_learning_source_metadata')
            record.update(split=metadata['producer_split'],group_key=metadata['family'],source_class=metadata['source_class'],
                source_class_basis='explicit host producer attestation')
        record['source_approval'] = ('host_approved_relation' if payload.get('host_approved') is True else
            'host_authorized_observation' if payload.get('host_authorized') is True else 'unspecified')
        if payload.get('scope'):
            record['source_scope'] = payload['scope']
            record['scope_metadata_mismatches'] = [name for name in scope
                if payload['scope'].get(name, '') != scope[name]]
        # One shared ALC: source namespaces are retained, never used to route,
        # partition, instantiate a learner or deny a reference in this export.
        if kind in ('teaching_relation','verified_execution','observed_recovery'):
            record['contexts'] = {}; record['verifier'] = None
            context_refs = {role: payload.get(role + '_ref') for role in ('baseline', 'conditioned', 'control')}
            # Keep explicit failure history accessible without admitting a repair
            # pair or inferring one from a shared tool name/task description.
            failed_ref = payload.get('failed_context_ref') if kind in ('verified_execution', 'observed_recovery') else None
            if kind == 'observed_recovery' and not nonempty(failed_ref) and payload.get('event_kind') == 'observed_failure':
                failed_ref = payload.get('conditioned_ref')
            if nonempty(failed_ref):
                context_refs['failed'] = failed_ref
            for role, reference in context_refs.items():
                if nonempty(reference):
                    try:
                        context = reader.read(reference)
                        producer=context
                        if context.get('schema')=='flydelta-learning-context.v1':
                            if context.get('capture_mode')!='model_generation' or not isinstance(context.get('chat'),dict):
                                raise ValueError('invalid_learning_context')
                            context=context['chat']
                        elif context.get('capture_mode'):
                            raise ValueError('typed_context_adapter_required:'+str(context['capture_mode']))
                        if not context_payload(context): raise ValueError('unsupported_context_payload')
                        record['contexts'][role] = {'source_ref': reference, 'payload': context}
                        if producer is not context:record['contexts'][role]['producer_payload']=producer
                    except (ValueError, OSError) as exc:
                        # Optional history must not block an independently
                        # verified positive-only observation.
                        issues = record.setdefault('history_issues', []) if role == 'failed' else record['issues']
                        issues.append(role + ':' + str(exc))
            if nonempty(payload.get('verifier_ref')):
                try: record['verifier'] = reader.read(payload['verifier_ref'])
                except (ValueError, OSError) as exc: record['issues'].append('verifier:' + str(exc))
            if payload.get('host_approved') is not True: record['issues'].append('relation_not_host_approved')
            if payload.get('status') != 'resolved': record['issues'].append('relation_not_resolved')
            if not record['contexts'].get('conditioned'): record['issues'].append('missing_conditioned_context')
            record['requires'] = ['explicit_study_partition', 'original_reference_ffn_capture_or_explicit_semantic_objective']
            if payload.get('positive_only') is True:
                record['requires'].append('explicit_positive_only_learning_admission')
        elif kind == 'layer_input_contrast':
            if not vectors(payload, ('baseline', 'conditioned', 'control')): record['issues'].append('invalid_layer_input_vectors')
            if payload.get('aligned') is not True: record['issues'].append('unaligned_trajectory')
            if payload.get('conditioned_host_verified') is not True: record['issues'].append('unverified_conditioned_trajectory')
            record['requires'] = ['explicit_study_partition', 'layer_input_target_adapter_not_ffn_residual']
        else:
            if not vectors(payload, ('values',)): record['issues'].append('invalid_positive_vector')
            if payload.get('host_authorized') is not True: record['issues'].append('observation_not_host_authorized')
            record['requires'] = ['explicit_study_partition', 'explicit_positive_only_learning_admission', 'layer_input_target_adapter']
        record['available_for_study'] = not record['issues']
        record['missing_model_identity'] = [name for name, value in record['model_identity'].items() if not value]
    except (ValueError, OSError) as exc:
        record['issues'].append(str(exc))
    return record


def merge_records(records):
    """Never reassign a producer split or hide conflicting duplicate content."""
    result = {}; groups = {}; examples = {}
    for row in records:
        if row['id'] in result:
            if result[row['id']] != row: raise ValueError('conflicting material identity')
            continue
        split = row['split']
        if split != 'unassigned':
            group = row['group_key']
            if group in groups and groups[group] != split: raise ValueError('learning family crosses producer partitions')
            groups[group] = split
            content = row.get('content')
            if content:
                # Same prompt in train and evaluation leaks even with different targets/IDs.
                prompt = content.get('input', content.get('prompt'))
                identity = key(prompt)
                if identity in examples and examples[identity] != split: raise ValueError('prompt crosses producer partitions')
                examples[identity] = split
        result[row['id']] = row
    return sorted(result.values(), key=lambda row: row['id'])


def inventory(records):
    return {'records': len(records), 'by_kind': dict(Counter(r['kind'] for r in records)),
        'by_split': dict(Counter(r['split'] for r in records)),
        'available_for_study': sum(r['available_for_study'] for r in records),
        'blocked_records': sum(bool(r['issues']) for r in records),
        'issues': dict(Counter(issue for row in records for issue in row['issues'])),
        'semantic_groups': len({r['group_key'] for r in records}),
        'by_source_namespace': dict(Counter(r['scope'].get('namespace_id', 'unspecified') for r in records)),
        'residual_training_ready': sum(r['residual_training_ready'] for r in records)}
