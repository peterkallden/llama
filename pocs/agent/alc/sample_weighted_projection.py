"""Scalar sample-weighted ridge with an optional weighted output PCA decoder.

Inputs are numerical matrices only. Centering, weight estimation and evaluation
belong to callers. Weights must have mean one so penalty has a shared scale.
"""
import numpy as np
from numerics.linear import ridge


def fit_projection(x, y, weights, penalty, rank=None):
    x, y, w = np.asarray(x, dtype=float), np.asarray(y, dtype=float), np.asarray(weights, dtype=float)
    if (x.ndim != 2 or y.ndim != 2 or not x.size or not y.size or len(x) != len(y)
            or w.shape != (len(x),) or not np.isfinite(x).all() or not np.isfinite(y).all()
            or not np.isfinite(w).all() or np.any(w <= 0) or not np.isclose(w.mean(), 1., rtol=1e-10, atol=1e-12)
            or not np.isfinite(penalty) or penalty <= 0):
        raise ValueError('invalid weighted projection inputs')
    root = np.sqrt(w)[:, None]
    if rank is None:
        return {'raw': ridge(x * root, y * root, penalty)}
    if isinstance(rank, bool) or not isinstance(rank, (int, np.integer)) or rank < 1:
        raise ValueError('invalid output rank')
    _, singular, vectors = np.linalg.svd(y * root, full_matrices=False)
    if rank > len(singular) or singular[rank-1] <= singular[0] * 1e-8:
        raise ValueError('collapsed output rank')
    decoder = vectors[:rank]
    return {'encoder': ridge(x * root, (y @ decoder.T) * root, penalty), 'decoder': decoder}
