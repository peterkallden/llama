"""Smallest feasible representation from comparable observed calibration behavior."""
from pareto import Candidate,Objective,Policy,analyze
import math


def behavioral_metrics(rows):
    if not rows:return {}
    seen=set();cohorts={'repair':[],'retention':[]};all_known=True;format_known=True;format_failures=0;format_count=0
    for row in rows:
        if row['case_id'] in seen or row['split'] not in ('calibration','retention') or row['cohort'] not in cohorts:
            raise ValueError('duplicate/noncalibration selection observation')
        if row.get('measurement_kind')!='observed_behavior':raise ValueError('selection requires observed behavior, not a forecast')
        seen.add(row['case_id']);cohorts[row['cohort']].append(row)
        for name in ('known','passed','reference_known','reference_passed','parser_valid'):
            if type(row.get(name))is not bool:raise ValueError('explicit boolean behavioral receipts required')
        all_known=all_known and row['known'] and row['reference_known']
        applicable=row.get('format_applicable',True)
        if type(applicable)is not bool:raise ValueError('explicit format applicability required')
        if applicable:
            format_count+=1;format_known=format_known and row.get('parser_checked') is True
            format_failures+=not row['parser_valid']
    result={'observations':len(rows),'known_observations':sum(r['known'] and r['reference_known'] for r in rows)}
    result['format_applicable_observations']=format_count
    if format_known:result['format_failure_rate']=format_failures/format_count if format_count else 0.
    # Keep measured functional magnitudes separate from semantic pass/fail.
    # Missing measurements remain missing, never perfect zeroes.
    for name in ('logit_max_abs','logit_rmse','kl_reference_to_candidate'):
        values=[r.get('functional_metrics',{}).get(name) for r in rows]
        if all(v is not None for v in values):
            if any(type(v) not in (int,float) or not math.isfinite(v) or v<0 for v in values):
                raise ValueError('invalid observed functional metric')
            result[name]=sum(values)/len(values)
            result[name+'_max']=max(values)
    if all_known:
        repair=cohorts['repair'];retention=cohorts['retention']
        if repair:
            result['repair_failure_rate']=sum(not r['passed'] for r in repair)/len(repair)
            result['task_failure_rate']=result['repair_failure_rate']
        if retention:
            result['retention_regression_rate']=sum(r['reference_passed'] and not r['passed'] for r in retention)/len(retention)
            result['retention_failure_rate']=sum(not r['passed'] for r in retention)/len(retention)
    return result


def select_growth(candidates,observations,expected_cases,policy=None, *, eligibility=None):
    if len(set(expected_cases))!=len(expected_cases) or not expected_cases:raise ValueError('explicit distinct calibration coverage required')
    if set(candidates)!=set(observations):raise ValueError('candidate/measurement coverage differs')
    if eligibility is not None and set(eligibility)!=set(candidates):raise ValueError('preservation candidate coverage differs')
    points=[];metrics={};blocked={}
    for identity,size in candidates.items():
        rows=observations[identity]
        if {r['case_id'] for r in rows}!=set(expected_cases):raise ValueError('unequal calibration observation coverage')
        metrics[identity]=behavioral_metrics(rows)
        if eligibility is not None:
            gate=eligibility[identity]
            if type(gate.get('accepted'))is not bool:raise ValueError('explicit preservation eligibility required')
            if not gate['accepted']:
                blocked[identity]=['preservation: '+r for r in gate['reasons']]
                continue
        points.append(Candidate(identity,size,metrics[identity]))
    chosen_policy=policy or Policy((Objective('repair_failure_rate'),Objective('retention_regression_rate')))
    result=analyze(points,chosen_policy)
    result['rejected'].update(blocked)
    if eligibility is not None:result['preservation']=eligibility
    if policy is None:
        result.update(selected=None,smallest_feasible=[],feasible_frontier=[],selection_reason='no explicit acceptance policy')
    result.update(metrics=metrics,coverage=list(expected_cases),measurement='observed calibration behavior; final evaluation excluded')
    return result
