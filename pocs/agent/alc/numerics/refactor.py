"""Task-independent QR/core-SVD refactoring of affine low-rank maps.

Input rows, when supplied, are already normalized and include the bias column.
An optional fixed SPD output metric uses the existing low-rank metric primitive.
Neither observations nor metrics imply behavioral approval.
"""
import numpy as np
from functional_condensation_math import metric_apply


def _factors(encoder, decoder):
    e, d = (np.asarray(v, dtype=float) for v in (encoder, decoder))
    if (e.ndim != 2 or d.ndim != 2 or e.shape[1] != d.shape[0]
            or not 1 <= len(d) <= min(e.shape[0], d.shape[1])
            or not np.isfinite(e).all() or not np.isfinite(d).all()):
        raise ValueError('invalid latent factors')
    return e, d


def _core(encoder, decoder):
    qe, re = np.linalg.qr(encoder, mode='reduced')
    qd, rd = np.linalg.qr(decoder.T, mode='reduced')
    return qe, re @ rd.T, qd


def operator_distance(encoder, decoder, other_encoder, other_decoder):
    """Absolute/comparative Frobenius errors without a width-squared product."""
    e, d = _factors(encoder, decoder)
    f, g = _factors(other_encoder, other_decoder)
    if e.shape[0] != f.shape[0] or d.shape[1] != g.shape[1]:
        raise ValueError('incompatible operator factors')
    _, core, _ = _core(np.c_[e, f], np.r_[d, -g])
    absolute = float(np.linalg.norm(core))
    _, baseline, _ = _core(e, d)
    norm = float(np.linalg.norm(baseline))
    return {'operator_error_fro':absolute, 'operator_norm_fro':norm,
            'operator_relative_error':None if norm == 0 else absolute / norm}


def refactor_latent_basis(encoder, decoder, rank=None, *, inputs=None,
                         sample_weights=None, output_metric=None, relative_tolerance=1e-8):
    """Refactor, merge numerical redundancy, or truncate one composed map.

    rank=None retains the input rank. The caller chooses whether numerical-rank
    diagnostics justify a smaller candidate; no automatic behavioral pruning.
    inputs selects empirical input second moments, including the affine bias.
    output_metric is {basis, weights, outside}, a fixed commuting SPD metric.
    Returned factors are FP32. Error receipts measure those stored factors.
    """
    e, d = _factors(encoder, decoder)
    if (not np.isfinite(relative_tolerance) or not 0 < relative_tolerance < 1
            or (rank is not None and (type(rank) is not int or not 1 <= rank <= len(d)))):
        raise ValueError('invalid refactoring rank or tolerance')
    rank = len(d) if rank is None else rank
    if output_metric is not None and inputs is None:
        raise ValueError('functional refactoring requires explicit input observations')
    def metric(values, power):
        if output_metric is None: return values
        if set(output_metric) != {'basis','weights','outside'}:
            raise ValueError('invalid output metric fields')
        weights = np.asarray(output_metric['weights'], dtype=float)
        outside = float(output_metric['outside'])
        # Validate before powers so invalid negative metrics cannot be hidden.
        metric_apply(values, output_metric['basis'], weights, outside)
        if weights.ndim != 1: raise ValueError('a fixed output metric is required')
        return metric_apply(values, output_metric['basis'], weights ** power, outside ** power)
    weighted_d = metric(d, .5)
    rows = None
    if inputs is None:
        if sample_weights is not None: raise ValueError('weights require input observations')
        left = e
    else:
        rows = np.asarray(inputs, dtype=float)
        w = np.ones(len(rows)) if sample_weights is None else np.asarray(sample_weights, dtype=float)
        if (rows.ndim != 2 or not len(rows) or rows.shape[1] != len(e)
                or w.shape != (len(rows),) or not np.isfinite(rows).all()
                or not np.isfinite(w).all() or np.any(w <= 0)):
            raise ValueError('invalid refactoring observations')
        left = (rows @ e) * np.sqrt(w / w.sum())[:, None]
    _, core, qd = _core(left, weighted_d)
    _, singular, vt = np.linalg.svd(core, full_matrices=False)
    if rank > len(singular): raise ValueError('insufficient observed rank for requested candidate')
    directions = qd @ vt[:rank].T
    # Fix SVD sign ambiguity before storage/hashing.
    for i in range(rank):
        if directions[np.argmax(np.abs(directions[:, i])), i] < 0: directions[:, i] *= -1
    # Zero modes retain independent decoder rows; zero encoder coefficients carry
    # zero function. A numerical floor only fixes the factor scaling, not rank.
    balance = np.sqrt(np.maximum(singular[:rank], max(float(singular[0]), 1.) * 1e-12))
    new_e = (e @ (weighted_d @ directions)) / balance
    new_d = metric(directions.T, -.5) * balance[:, None]
    new_e, new_d = new_e.astype(np.float32), new_d.astype(np.float32)
    if not np.isfinite(new_e).all() or not np.isfinite(new_d).all():
        raise ValueError('nonfinite stored refactoring')
    distance = operator_distance(e, d, new_e, new_d)
    numerical_rank = int(np.sum(singular > relative_tolerance * singular[0])) if singular[0] else 0
    report = {**distance, 'method':'functional' if output_metric is not None else 'statistical' if rows is not None else 'algebraic',
              'parent_rank':len(d), 'rank':rank, 'numerical_rank':numerical_rank,
              'relative_tolerance':relative_tolerance, 'singular_values':singular.tolist(),
              'core_shape':list(core.shape), 'factorization':'thin_qr_core_svd',
              'stored_dtype':'float32', 'functional_approval':False}
    if rows is not None:
        error = (rows @ e) @ weighted_d - metric((rows @ new_e) @ new_d, .5)
        report['empirical_metric_mse'] = float(np.sum(w[:, None] * error ** 2) / (w.sum() * d.shape[1]))
    return new_e, new_d, report
