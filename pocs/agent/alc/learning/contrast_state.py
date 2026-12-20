"""Typed cross-context correction learning; never original-reference admission.

The target is a change relative to the frozen parent prediction, rather than
an absolute conditioned state. A contrast is not by itself a verified repair.
"""
import numpy as np
from artifacts.predictors import predict
from numerics.incremental import update_predictor
from .sideband import normalize_observation, validate_parameters


def fit_contrast_states(parameters, pairs, replay, binding, penalty, gain=1.):
    width, _ = validate_parameters(parameters)
    if not pairs or width != binding['width'] or not np.isfinite(gain) or gain <= 0:
        raise ValueError('missing/incompatible contrast targets or gain')
    before = []; after = []; weights = []; corrections = []; seen = set()
    for pair in pairs:
        if (pair.get('kind') != 'cross_context_state_contrast' or pair.get('partition') != 'train'
                or pair.get('binding') != binding or not pair.get('base_scenario')
                or not pair.get('view_scenario') or pair['base_scenario'] == pair['view_scenario']
                or not pair.get('base_capture_sha256') or not pair.get('target_capture_sha256')
                or pair['base_scenario'] in seen):
            raise ValueError('invalid contrast provenance/partition')
        vectors = [np.asarray(pair.get(name), dtype=float) for name in ('base_before', 'base_after', 'target_after')]
        if any(v.shape != (width,) or not np.isfinite(v).all() for v in vectors):
            raise ValueError('invalid contrast state vectors')
        x, control, positive = vectors
        correction = gain * (positive - control)
        before.append(x); after.append(x + predict(parameters, x) + correction)
        corrections.append(correction); weights.append(1.); seen.add(pair['base_scenario'])
    count = len(before)
    for item in replay:
        row = normalize_observation(item, binding)
        before.append(row['before']); after.append(row['after']); weights.append(row['weight'])
    updated = update_predictor(parameters, before, after, weights, penalty)
    for name in ('decoder', 'input_mean', 'input_scale', 'target_mean'):
        if name in parameters: np.testing.assert_array_equal(updated[name], parameters[name])
    if sum(v.nbytes for v in updated.values()) != sum(v.nbytes for v in parameters.values()):
        raise ValueError('contrast learner changed capacity')
    def correction_error(p):
        return float(np.mean([(predict(p, before[i]) - predict(parameters, before[i]) - corrections[i]) ** 2 for i in range(count)]))
    def replay_error(p):
        return None if not replay else float(np.mean([(np.asarray(before[i]) + predict(p, before[i]) - after[i]) ** 2 for i in range(count, len(before))]))
    return updated, {'contrast_targets': count, 'replay_targets': len(replay), 'penalty': penalty, 'gain': gain,
        'correction_mse_before': correction_error(parameters), 'correction_mse_after': correction_error(updated),
        'replay_mse_before': replay_error(parameters), 'replay_mse_after': replay_error(updated)}
