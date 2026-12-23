"""Source qualification decisions. No fitting, split assignment or activation."""
from artifacts.learning_material import key
from runtime.repair_learning import repair_verdicts_eligible

ROLES = ('baseline', 'conditioned', 'control')
MODEL_FIELDS = ('model_profile_fingerprint', 'tokenizer_fingerprint', 'template_fingerprint', 'capture_layout_revision')


def candidate_key(row):
    return key({name: row.get(name) for name in ('kind', 'source_catalogue', 'source_ref', 'scope',
        'source_payload', 'model_identity', 'contexts', 'verifier')})


def route(row):
    kind = row['kind']
    if kind == 'learning_admission': return 'reference_imitation'
    if kind in ('decision_observation','improvement_attempt'): return 'candidate'
    if kind in ('verified_execution','observed_recovery'): return 'positive'
    if kind == 'original_reference': return 'original_reference'
    if kind in ('text_sft', 'layer_input_positive'): return 'positive'
    if kind in ('text_dpo', 'layer_input_contrast'): return 'repair'
    if kind == 'teaching_relation': return 'positive' if row['source_payload'].get('positive_only') is True else 'repair'
    return 'unsupported'


def request_for(row, identity, binding):
    roles = ('conditioned',) if route(row) in ('positive','reference_imitation') else ROLES
    return {'schema': 'alc-qualification-request.v1', 'candidate_key': candidate_key(row),
        'source_ref': row['source_ref'], 'scope': row.get('scope', {}), 'route': route(row),
        'task_key':row['source_payload'].get('task_fingerprint'),'family':row['group_key'],'producer_split':row['split'],
        'objective':row['source_payload'].get('objective'),
        'model_identity': identity, 'binding': binding,
        'contexts': {role: row.get('contexts', {}).get(role) for role in roles},
        'context_sha256': {role: key(row.get('contexts', {}).get(role, {}).get('payload')) for role in roles},
        'verifier': row.get('verifier'), 'verifier_sha256': key(row.get('verifier'))}


def verification_key(request):
    # Provenance remains on the candidate. A frozen execution depends on the
    # actual model inputs/contracts, not resource URIs or namespace labels.
    contexts={role:{k:v for k,v in context['payload'].items() if k!='n_predict'}
              for role,context in request['contexts'].items() if context is not None}
    identity = {'binding':request['binding'],'model_identity':request['model_identity'],
                'contexts':contexts,'verifier_sha256':request['verifier_sha256']}
    if request.get('route') == 'reference_imitation': identity['objective'] = 'reference_imitation'
    return key(identity)


def source_checks(row, identity):
    if route(row) == 'candidate':
        issues = list(row.get('issues') or ['typed_verification_required'])
        return ('rejected' if any('invalid_' in issue for issue in issues) else 'pending'), issues
    if route(row) == 'unsupported': return 'pending', ['unsupported_source_kind']
    payload = row['source_payload']
    if route(row) == 'reference_imitation':
        if any('invalid_' in issue for issue in row.get('issues',[])): return 'rejected', row['issues']
        if row.get('available_for_study') is not True: return 'pending', row.get('issues',[]) or ['training_permission_missing']
        if payload.get('permission',{}).get('state') != 'approved': return 'pending', ['training_permission_missing']
        return None, []
    if row['kind']=='observed_recovery':return 'pending',['host_verification_missing',*row.get('issues',[])]
    if row['kind'] not in ('teaching_relation','verified_execution'): return 'pending', ['typed_source_adapter_required']
    if payload.get('status') == 'rejected' or payload.get('host_approved') is False:
        return 'rejected', ['source_not_approved']
    if payload.get('host_approved') is not True or payload.get('status') != 'resolved':
        return 'pending', ['source_approval_missing']
    mismatches = [field for field in MODEL_FIELDS if row.get('model_identity', {}).get(field) and
                  row['model_identity'][field] != identity[field]]
    if mismatches: return 'rejected', ['model_identity_mismatch:' + ','.join(mismatches)]
    issues = row.get('issues', [])
    if any('integrity_mismatch' in issue or 'invalid_' in issue for issue in issues):
        return 'rejected', ['invalid_source_material', *issues]
    roles = ('conditioned',) if route(row) in ('positive','reference_imitation') else ROLES
    missing = [role for role in roles if role not in row.get('contexts', {})]
    if missing or row.get('available_for_study') is not True:
        return 'pending', ['source_material_incomplete', *('missing_context:' + role for role in missing), *issues]
    if not row.get('verifier'): return 'pending', ['semantic_verifier_missing']
    if route(row) == 'repair' and len({key(row['contexts'][role]['payload']) for role in roles}) != len(roles):
        return 'rejected', ['repair_contexts_not_distinct']
    return None, []


def qualify(row, identity, binding, evidence=None, *, source_class='unknown'):
    if source_class not in ('unknown', 'natural_observation', 'controlled_experiment'):
        raise ValueError('unsupported explicit source classification')
    classification_basis = row.get('source_class_basis', 'operator attestation; not inferred from namespace or approval')
    if source_class != row.get('source_class', 'unknown'):
        classification_basis = 'qualification classification override; original source attestation retained in imported material'
    status, reasons = source_checks(row, identity)
    source_execution = row.get('source_execution',row.get('source_payload', {}).get('source_execution', {}))
    if source_execution.get('model_sha256') and source_execution['model_sha256'] != binding['model_sha256']:
        status, reasons = 'rejected', ['source_model_digest_mismatch']

    request = request_for(row, identity, binding)
    result = {'schema': 'alc-source-qualification.v1', 'candidate_key': request['candidate_key'],
        'material_id': row['id'], 'source_ref': row['source_ref'], 'source_catalogue': row.get('source_catalogue'),
        'scope': row.get('scope', {}), 'route': route(row), 'producer_split': row['split'],
        'task_key': row['source_payload'].get('task_fingerprint'), 'family': row['group_key'],
        'source_class': source_class, 'source_class_basis': classification_basis,
        'source_execution': source_execution, 'reference_execution_kind': 'base',
        'model_identity': identity, 'source_model_identity':row.get('model_identity',{}), 'binding': binding, 'context_sha256': request['context_sha256'],
        'verifier_sha256': request['verifier_sha256'], 'verification_key':verification_key(request), 'training_ready': False,
        'remaining': ['explicit_study_partition', 'typed_reference_target'], 'production_eligible': False}
    if status is None:
        if evidence is None:
            status, reasons = 'pending', ['bound_verification_missing']
        elif (evidence.get('verification_key') != verification_key(request) or evidence.get('reference_execution') is not True or
              evidence.get('binding') != binding):
            status, reasons = 'rejected', ['verification_binding_mismatch']
        elif route(row) == 'reference_imitation' and (evidence.get('objective') != 'reference_imitation' or
                evidence.get('semantic_verification') != 'model_assessed'):
            status, reasons = 'rejected', ['imitation_evidence_objective_mismatch']
        elif route(row) == 'reference_imitation':
            status, reasons = 'approved', ['original_reference_captured_for_model_assessed_imitation']
            result['semantic_verification'] = 'model_assessed'
        else:
            verdicts = evidence.get('roles', {})
            result['verification_summary']={role:{name:verdict.get(name) for name in
                ('oracle_known','intent_fields_match','parser_valid','stop')} for role,verdict in verdicts.items()}
            roles = tuple(request['contexts'])
            if set(verdicts) != set(roles) or any(v.get('oracle_known') is not True for v in verdicts.values()):
                status, reasons = 'pending', ['semantic_verification_unknown']
            elif any(v.get('stop') != 'eog' for v in verdicts.values()):
                status, reasons = 'pending', ['reference_completion_incomplete']
            elif route(row) == 'positive':
                passed = verdicts['conditioned'].get('intent_fields_match') is True and verdicts['conditioned'].get('parser_valid') is True
                status, reasons = ('approved', ['positive_behavior_verified']) if passed else ('rejected', ['positive_behavior_failed'])
            else:
                passed = repair_verdicts_eligible(verdicts)
                status, reasons = ('approved', ['repair_behavior_verified']) if passed else ('rejected', ['repair_contrast_not_established'])
            result['verification_evidence_sha256'] = key(evidence)
    result.update(status=status, reasons=reasons)
    result['decision_key'] = key(result)
    return result
