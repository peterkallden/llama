"""Actual measured candidate metrics and size/error frontiers."""
import math
from statistics import mean
from pareto import Candidate, Objective, Policy, analyze

DEFAULT_OBJECTIVES = (Objective("endpoint_kl"), Objective("continuation_kl"))

def evaluate_batches(batches, policy=None, partition='evaluation'):
    """Pool comparable ranks within each scope, never across execution/data scopes."""
    groups = {}
    for batch in batches:
        scope, report = batch['scope'], batch['report']
        rows = [r for r in report['comparisons'] if r['split'] == partition]
        contexts = sorted(s for s,e in report['reference_tasks'].items() if e['split'] == partition)
        horizon = report['probe_manifest']['horizon']
        if not contexts or type(horizon) is not int or horizon < 0: raise ValueError('invalid evaluation coverage')
        by_key = {(r['scenario'],r['arm'],r['step']):r for r in rows}
        expected={(s,a,t) for s in contexts for a in report['probe_manifest']['arm_names'] for t in range(horizon+1)}
        if len(by_key) != len(rows) or set(by_key)!=expected: raise ValueError('incomplete or duplicate evaluation observations')
        for row in rows:
            value=row['kl_reference_to_candidate']
            if type(value) not in (int,float) or not math.isfinite(value) or value<0: raise ValueError('invalid measured KL')
        identities = []
        for scenario in contexts:
            for step in range(horizon+1):
                row = by_key[scenario,'identity',step]
                if row['kl_reference_to_candidate'] != 0 or row['logit_max_abs'] != 0:
                    raise ValueError('nonidentity reference execution')
                identities.append((scenario,step,row['reference_top1'],row['reference_choice']))
        signature = {'data_key':batch.get('data_key'),'partition':partition,'contexts':contexts,'horizon':horizon,'reference':identities,
            'execution':report['execution_metadata'],'model_sha256':report['probe_manifest']['model_sha256'],
            'patch_layer':report['probe_manifest']['patch_layer'],
            'expected_choices':[(s,report['reference_tasks'][s]['expected_choice']) for s in contexts]}
        group = groups.setdefault(scope,{'signature':signature,'artifacts':{},'excluded_arms':set()})
        if group['signature'] != signature: raise ValueError('incomparable evaluation batches in one scope')
        group['excluded_arms'].update(set(report['probe_manifest']['arm_names'])-set(batch['artifacts']))
        for arm, artifact in batch['artifacts'].items():
            first = [by_key[s,arm,0] for s in contexts]
            metrics = {'endpoint_kl':mean(r['kl_reference_to_candidate'] for r in first),
                'endpoint_kl_max':max(r['kl_reference_to_candidate'] for r in first),
                'choice_accuracy':mean(r['candidate_choice']==report['reference_tasks'][r['scenario']]['expected_choice'] for r in first)}
            if horizon:
                continuation = [mean(by_key[s,arm,t]['kl_reference_to_candidate'] for t in range(1,horizon+1)) for s in contexts]
                metrics.update(continuation_kl=mean(continuation),continuation_kl_max=max(continuation),
                    continuation_kl_step_max=max(by_key[s,arm,t]['kl_reference_to_candidate'] for s in contexts for t in range(1,horizon+1)))
            geometric = batch.get('geometric',{}).get(arm)
            if geometric is not None:
                if len(geometric)!=len(contexts) or {r['scenario'] for r in geometric}!=set(contexts):
                    raise ValueError('incomplete geometric evaluation coverage')
                if any(type(r['residual_mse']) not in (int,float) or not math.isfinite(r['residual_mse']) or r['residual_mse']<0 for r in geometric):raise ValueError('invalid measured geometric error')
                metrics['geometric_mse']=mean(r['residual_mse'] for r in geometric)
            identity = artifact['sha256']
            if not isinstance(identity,str) or not identity: raise ValueError('missing artifact identity')
            candidate = {'size':artifact['parameter_bytes'],'metrics':metrics,'aliases':[artifact.get('candidate_id',arm)],'artifact_sha256':identity}
            if identity in group['artifacts']:
                previous = group['artifacts'][identity]
                if previous['size']!=candidate['size'] or previous['metrics']!=metrics:
                    raise ValueError('same artifact has inconsistent size or measurements')
                previous['aliases'] += candidate['aliases']
            else: group['artifacts'][identity]=candidate
    output = {}
    for scope,group in sorted(groups.items()):
        candidates = []; records = {}
        for artifact in group['artifacts'].values():
            artifact['aliases']=sorted(set(artifact['aliases']));identifier=artifact['aliases'][0]
            if identifier in records: raise ValueError('candidate identifier reused by different artifacts')
            candidates.append(Candidate(identifier,artifact['size'],artifact['metrics']));records[identifier]=artifact
        result = analyze(candidates,policy if policy is not None else Policy(DEFAULT_OBJECTIVES))
        if policy is None:
            result.update(selected=None,feasible_frontier=None,smallest_feasible=None,policy=None,selection_reason='no acceptance policy supplied; frontier only')
        result.update(candidates={key:records[key] for key in sorted(records)},selection_requested=policy is not None,comparison_scope=group['signature'],excluded_arms=sorted(group['excluded_arms']))
        output[scope]=result
    return {'schema':'alc-representation-selection.v1','groups':output,'partition':partition,
        'size_unit':'resident FP32 parameter bytes, including normalization and bias',
        'frontier_objectives':[{'metric':o.metric,'direction':o.direction} for o in (policy.objectives if policy is not None else DEFAULT_OBJECTIVES)],
        'evidence':'observed evaluation metrics; selection is not an independent validation of its winner',
        'production_eligible':False}
