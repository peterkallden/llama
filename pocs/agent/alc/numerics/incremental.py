"""Proximal updates of existing linear predictors with fixed representation axes."""
import numpy as np
from .linear import ridge
from functional_condensation_math import functional_latent_fit


def update_predictor(parameters, before, after, weights, penalty, *, prior="encoder"):
    """Minimize weighted output error + penalty * ||new - previous||_F^2.

    prior='function' penalizes ||delta_encoder @ decoder||_F^2; 'encoder'
    preserves the historical parameter-space objective.
    Update only the encoder/full regression matrix. Reuse decoder, means and
    scale exactly. The existing predictor is the prior, never a random restart.
    """
    if prior not in ('encoder', 'function'):raise ValueError('unsupported update prior')
    before, after, w = [np.asarray(v, dtype=float) for v in (before, after, weights)]
    if (before.ndim != 2 or not before.size or after.shape != before.shape or w.shape != (len(before),)
            or not np.isfinite(before).all() or not np.isfinite(after).all()
            or not np.isfinite(w).all() or np.any(w <= 0) or not np.isfinite(penalty) or penalty <= 0):
        raise ValueError('invalid incremental observations or penalty')
    w = w / w.mean()
    x = np.c_[(before-parameters['input_mean'])/parameters['input_scale'],np.ones(len(before))]
    y = after-before-parameters['target_mean']
    result = {k:np.array(v,copy=True) for k,v in parameters.items()}
    if 'raw' in parameters:
        previous = parameters['raw'].astype(float); error = y-x @ previous
        root = np.sqrt(w)[:,None]; delta = ridge(x*root,error*root,penalty)
        result['raw'] = (previous+delta).astype(np.float32)
    else:
        previous = parameters['encoder'].astype(float); decoder = parameters['decoder'].astype(float)
        error = y-(x @ previous) @ decoder
        # An empty basis with outside=1 is the existing Euclidean output metric.
        basis = np.empty((0,y.shape[1])); empty_weights = np.empty((len(x),0))
        root = np.sqrt(w)[:,None]
        if prior == 'function':
            # Both output loss and composed-function prior contain D D^T.
            # For full-row-rank D the latent metric cancels. Solve projected
            # targets stably, without constructing ED or a width-square matrix.
            singular = np.linalg.svd(decoder, compute_uv=False)
            if singular[-1] <= singular[0]*1e-8:raise ValueError('collapsed decoder for function prior')
            target = np.linalg.lstsq(decoder.T,error.T,rcond=None)[0].T
            delta = ridge(x*root,target*root,penalty)
        else:
            delta, _ = functional_latent_fit(x*root,error*root,decoder,basis,empty_weights,1.,penalty)
        result['encoder'] = (previous+delta).astype(np.float32)
    if any(not np.isfinite(v).all() for v in result.values()):raise ValueError('nonfinite incremental predictor')
    return result
