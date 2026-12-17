"""Per-frame response observation adapters, independent of study workflows."""
import copy
import numpy as np

def metric_report(report,metric):
    if metric=='endpoint':return report
    result=copy.deepcopy(report);rows={}
    for row in report['trajectory_response_profiles']:rows.setdefault(row['scenario'],[]).append(row)
    output=[]
    for scenario,frames in rows.items():
        frames.sort(key=lambda r:r['step'])
        if [r['step'] for r in frames]!=[1,2,3]:raise ValueError('missing continuation profile')
        aggregate=copy.deepcopy(frames[0]);aggregate['kind']='response_profile';aggregate.pop('step')
        aggregate['profile']['key']+=':continuation-1to3'
        for i,curve in enumerate(aggregate['profile']['curves']):
            for frame in frames:
                if frame['profile']['curves'][i]['amplitudes']!=curve['amplitudes']:raise ValueError('frame displacement mismatch')
            for sign in ('positive_kl','negative_kl'):curve[sign]=np.mean([f['profile']['curves'][i][sign] for f in frames],axis=0).tolist()
        for error in aggregate['errors']:
            matched=[next(e for e in f['errors'] if e['name']==error['name']) for f in frames]
            if any(e['coefficients']!=error['coefficients'] or e['outside_squared']!=error['outside_squared'] for e in matched):raise ValueError('frame projection mismatch')
            error['actual_kl']=float(np.mean([e['actual_kl'] for e in matched]))
        output.append(aggregate)
    result['response_profiles']=output
    return result
