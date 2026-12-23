"""Source-bound repair recapture, admission and typed training pairs."""
import copy
import numpy as np
from artifacts.learning_material import key

ROLES = ('baseline', 'conditioned', 'control')


def prepare_repairs(material, plan):
    index = {r['id']:r for r in material}; cases = {}; links = []; seen = set()
    partitions = plan['partitions']
    if not partitions or any(s not in ('train','evaluation') for s in partitions.values()):
        raise ValueError('explicit group partitions required')
    for selection in plan['relations']:
        identity = selection['material_id']; row = index[identity]; payload = row['source_payload']
        if (identity in seen or row['kind'] != 'teaching_relation' or row.get('available_for_study') is not True
                or payload.get('host_approved') is not True or payload.get('status') != 'resolved'
                or payload.get('positive_only') or not row.get('verifier')):
            raise ValueError('unapproved/incomplete repair relation')
        seen.add(identity); split = partitions[row['group_key']]
        if row['split'] not in ('unassigned',split): raise ValueError('producer split cannot change')
        if set(selection['chats']) != set(ROLES): raise ValueError('incomplete repair views')
        roles = {}
        for role in ROLES:
            context = row['contexts'][role]
            if selection['source_context_sha256'][role] != key(context['payload']): raise ValueError('source context changed')
            chat = copy.deepcopy(selection['chats'][role])
            if chat.get('tool_output_format') not in ('dsl','compact_dsl') or chat.get('tool_schema_source') != 'builtin_catalog':
                raise ValueError('repair study requires declared production DSL/catalog')
            scenario = 'repair-' + key(chat)[:24]
            if scenario in cases and cases[scenario]['split'] != split: raise ValueError('context crosses groups/splits')
            cases.setdefault(scenario, {'scenario':scenario,'split':split,'chat':chat})
            roles[role] = scenario
        if len(set(roles.values())) != 3: raise ValueError('repair roles must have distinct inputs')
        links.append({'material_id':identity,'source_id':row['source_id'],'source_ref':row['source_ref'],
            'group':row['group_key'],'split':split,'roles':roles,'verifier':copy.deepcopy(row['verifier']),
            'verifier_sha256':key(row['verifier']), 'source_scope':copy.deepcopy(row['scope'])})
    if not links: raise ValueError('empty repair selection')
    return list(cases.values()), links


def repair_verdicts_eligible(verdicts):
    return (set(verdicts)==set(ROLES) and all(v.get('stop')=='eog' and v.get('oracle_known') is True for v in verdicts.values())
        and verdicts['baseline'].get('parser_valid') is True and verdicts['baseline'].get('intent_fields_match') is False
        and verdicts['conditioned'].get('parser_valid') is True and verdicts['conditioned'].get('intent_fields_match') is True
        and verdicts['control'].get('intent_fields_match') is False)


def verified_pairs(links, reference, scores, binding, capture_sha256, evidence_sha256):
    manifest = reference.manifest
    if (manifest['width'] != binding['width'] or manifest['architecture'] != binding['architecture']
            or binding['layer'] not in manifest['layers'] or binding['operation'] != 'ffn_residual'
            or not capture_sha256 or not evidence_sha256): raise ValueError('repair capture binding mismatch')
    pairs = []; rejected = []; seen = set()
    for link in links:
        if link['split'] != 'train': continue
        ids = link['roles']; verdicts = {role:scores[ids[role]] for role in ROLES}
        eligible = repair_verdicts_eligible(verdicts)
        if not eligible:
            rejected.append({'material_id':link['material_id'],'reason':'current baseline-fail/conditioned-pass/control-fail not established'})
            continue
        base = reference.records[ids['baseline']]; positive = reference.records[ids['conditioned']]
        if any(reference.records[s]['row']['split'] != 'train' for s in ids.values()): raise ValueError('repair split differs from capture')
        target_key = (ids['baseline'],ids['conditioned'])
        if target_key in seen: continue
        if any(p['base_scenario']==ids['baseline'] for p in pairs): raise ValueError('ambiguous targets for one baseline')
        seen.add(target_key)
        pairs.append({'kind':'verified_repair_state','partition':'train','binding':copy.deepcopy(binding),
            'base_scenario':ids['baseline'],'view_scenario':ids['conditioned'],'base_before':base['row']['before'],
            'base_after':base['state'].tolist(),'target_after':positive['state'].tolist(),
            'base_capture_sha256':capture_sha256,'target_capture_sha256':capture_sha256,
            'repair_evidence':{'source_id':link['source_id'],'source_ref':link['source_ref'],'material_id':link['material_id'],
                'group':link['group'],'verifier_sha256':link['verifier_sha256'],'receipt_sha256':evidence_sha256,
                'baseline_passed':False,'conditioned_passed':True,'control_passed':False,
                'control_scenario':ids['control']}})
    return pairs, rejected


def fit_repairs(parameters, pairs, replay, binding, penalty, objective="contrast_delta"):
    from learning.contrast_state import fit_contrast_states
    from learning.positive_state import fit_positive_states
    if objective not in ("contrast_delta","positive_state"): raise ValueError("unsupported repair objective")
    targets = []
    for pair in pairs:
        evidence = pair.get('repair_evidence',{})
        if (pair.get('kind') != 'verified_repair_state' or evidence.get('baseline_passed') is not False
                or evidence.get('conditioned_passed') is not True or evidence.get('control_passed') is not False
                or not all(evidence.get(k) for k in ('source_id','source_ref','material_id','group','verifier_sha256','receipt_sha256','control_scenario'))):
            raise ValueError('verified repair evidence required')
        target = copy.deepcopy(pair); target['kind'] = 'cross_context_state_contrast' if objective=='contrast_delta' else 'cross_context_state_candidate'; targets.append(target)
    fit = fit_contrast_states if objective=="contrast_delta" else fit_positive_states
    return fit(parameters, targets, replay, binding, penalty)


def training_corrections(pairs):
    if not pairs or any(p.get('kind')!='verified_repair_state' or p.get('partition')!='train' for p in pairs):
        raise ValueError('growth requires training-only verified repair targets')
    return np.asarray([np.asarray(p['target_after'],float)-np.asarray(p['base_after'],float) for p in pairs])


def retention_cases(old_cases, plan):
    """Keep old same-family behavior distinct from family-held-out evidence."""
    result = []; seen = set()
    selections = [(s, False) for s in plan['retention_scenarios']]
    selections += [(s, True) for s in plan.get('retention_revisit_scenarios', [])]
    for scenario, revisit in selections:
        if scenario in seen: raise ValueError('duplicate retention selection')
        seen.add(scenario); case = copy.deepcopy(old_cases[scenario])
        groups = {a['group'] for a in case['sources']}
        if not groups: raise ValueError('retention source groups missing')
        if not revisit and (case['split']!='evaluation' or any(plan['partitions'].get(g)!='evaluation' for g in groups)):
            raise ValueError('family-held-out retention overlaps training')
        case['prior_split'] = case['split']; case['split'] = 'evaluation'
        case['retention_scope'] = 'historical_revisit' if revisit else 'source_family_held_out'
        result.append(case)
    if not result: raise ValueError('retention selection is empty')
    return result


def positive_target_errors(parameters, pairs):
    from artifacts.predictors import predict
    training_corrections(pairs)  # Keep the same train-only typed admission boundary.
    return np.asarray([np.asarray(p['target_after'],float)-np.asarray(p['base_before'],float)-predict(parameters,p['base_before']) for p in pairs])


def fit_learning_states(parameters,pairs,replay,binding,penalty,objective='positive_state', *, prior='encoder'):
    """Host adapter for verified repairs and original positive-only targets."""
    if objective!='positive_state':
        if prior != 'encoder':raise ValueError('function prior requires positive-state objective')
        return fit_repairs(parameters,pairs,replay,binding,penalty,objective)
    converted=[]
    for pair in pairs:
        if pair.get('kind')=='verified_repair_state':
            # Keep the existing admission contract, even in a mixed batch.
            evidence=pair.get('repair_evidence',{})
            if (evidence.get('baseline_passed') is not False or evidence.get('conditioned_passed') is not True or evidence.get('control_passed') is not False
                    or not all(evidence.get(k) for k in ('source_id','source_ref','material_id','group','verifier_sha256','receipt_sha256','control_scenario'))):
                raise ValueError('verified repair evidence required')
        elif pair.get('kind')=='verified_positive_state':
            proof=pair.get('positive_evidence',{})
            if proof.get('passed') is not True or not proof.get('receipt_sha256') or not proof.get('source_ref'):
                raise ValueError('verified positive evidence required')
        else:raise ValueError('unsupported verified state objective')
        converted.append({**copy.deepcopy(pair),'kind':'cross_context_state_candidate'})
    from learning.positive_state import fit_positive_states
    return fit_positive_states(parameters,converted,replay,binding,penalty,prior=prior)


def learning_target_errors(parameters,pairs):
    from artifacts.predictors import predict
    if not pairs or any(p.get('kind') not in ('verified_repair_state','verified_positive_state') or p.get('partition')!='train' for p in pairs):
        raise ValueError('growth requires verified training targets')
    return np.asarray([np.asarray(p['target_after'],float)-np.asarray(p['base_before'],float)-predict(parameters,p['base_before']) for p in pairs])
