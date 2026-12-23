"""Experimental positive state targets; separate from original-reference admission."""
import numpy as np
from numerics.incremental import update_predictor
from artifacts.predictors import predict
from .sideband import normalize_observation,validate_parameters


def fit_positive_states(parameters,pairs,replay,binding,penalty, *, prior="encoder"):
    width,_=validate_parameters(parameters)
    if not pairs or width!=binding['width']:raise ValueError('missing or incompatible positive targets')
    before=[];after=[];weights=[];seen=set()
    for pair in pairs:
        if (pair.get('kind')!='cross_context_state_candidate' or pair.get('partition')!='train' or pair['binding']!=binding or
                not pair.get('base_scenario') or not pair.get('view_scenario') or not pair.get('base_capture_sha256') or not pair.get('target_capture_sha256') or pair['base_scenario'] in seen):
            raise ValueError('invalid positive state target provenance/partition')
        if any(np.asarray(pair[name]).shape!=(width,) for name in ('base_before','target_after')): raise ValueError('positive target width differs')
        seen.add(pair['base_scenario']);before.append(pair['base_before']);after.append(pair['target_after']);weights.append(1.)
    count=len(before)
    for item in replay:
        row=normalize_observation(item,binding);before.append(row['before']);after.append(row['after']);weights.append(row['weight'])
    updated=update_predictor(parameters,before,after,weights,penalty,prior=prior)
    for name in ('decoder','input_mean','input_scale','target_mean'):
        if name in parameters:np.testing.assert_array_equal(updated[name],parameters[name])
    if sum(v.nbytes for v in updated.values())!=sum(v.nbytes for v in parameters.values()):raise ValueError('positive learner changed capacity')
    def errors(p,start,end):
        return [float(np.mean((np.asarray(before[i],float)+predict(p,before[i])-np.asarray(after[i],float))**2)) for i in range(start,end)]
    return updated,{'update_prior':prior,'positive_targets':count,'replay_targets':len(replay),'penalty':penalty,
        'positive_state_mse_before':float(np.mean(errors(parameters,0,count))),
        'positive_state_mse_after':float(np.mean(errors(updated,0,count))),
        'replay_mse_before':None if not replay else float(np.mean(errors(parameters,count,len(before)))),
        'replay_mse_after':None if not replay else float(np.mean(errors(updated,count,len(before))))}
