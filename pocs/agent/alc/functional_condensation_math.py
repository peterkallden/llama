"""Generic finite-metric regression and fixed-decoder latent prediction."""
import numpy as np
from numerics.linear import ridge


def metric_apply(values, basis, weights, outside):
    """Apply commuting SPD metrics, without constructing width-squared matrices."""
    v = np.asarray(values, dtype=float)
    b = np.asarray(basis, dtype=float)
    w = np.asarray(weights, dtype=float)
    if (b.ndim != 2 or v.shape[-1] != b.shape[1] or w.shape[-1] != b.shape[0]
            or not np.isfinite(v).all() or not np.isfinite(w).all() or not np.isfinite(b).all()
            or np.any(w <= 0) or not np.isfinite(outside) or outside <= 0
            or not np.allclose(b @ b.T, np.eye(len(b)), atol=1e-8, rtol=1e-8)):
        raise ValueError('invalid metric arrays')
    return outside * v + ((v @ b.T) * (w - outside)) @ b


def weighted_residual_fit(x, y, basis, weights, outside, penalty):
    x, y = np.asarray(x, dtype=float), np.asarray(y, dtype=float)
    basis = np.asarray(basis, dtype=float)
    w = np.asarray(weights, dtype=float)
    if x.ndim != 2 or y.ndim != 2 or len(x) != len(y) or w.shape != (len(x), len(basis)) or not np.isfinite(x).all() or not np.isfinite(penalty) or penalty <= 0:
        raise ValueError('invalid weighted regression shapes or penalty')
    metric_apply(y, basis, w, outside)
    background = ridge(x, y, penalty / outside)
    targets = y @ basis.T
    columns = []
    for i in range(len(basis)):
        root = np.sqrt(w[:, i:i+1])
        columns.append(ridge(x * root, targets[:, i:i+1] * root, penalty))
    projected = np.concatenate(columns, axis=1)
    return background + (projected - background @ basis.T) @ basis


def metric_decoder(y, basis, average_weights, outside, rank):
    """Weighted PCA decoder, with ordinary PCA as the identity-metric case."""
    y = np.asarray(y, dtype=float)
    basis = np.asarray(basis, dtype=float)
    average_weights = np.asarray(average_weights, dtype=float)
    if np.any(average_weights <= 0) or outside <= 0: raise ValueError('nonpositive PCA metric')
    transformed = metric_apply(y, basis, np.sqrt(average_weights), np.sqrt(outside))
    _, singular, vectors = np.linalg.svd(transformed, full_matrices=False)
    if rank <= 0 or rank > len(singular) or singular[rank-1] <= singular[0] * 1e-8:
        raise ValueError('unsupported noncollapsed latent rank')
    teacher = vectors[:rank].T
    decoder = metric_apply(teacher.T, basis, 1 / np.sqrt(average_weights), 1 / np.sqrt(outside))
    return teacher, decoder, singular


def functional_latent_fit(x, y, decoder, basis, weights, outside, penalty):
    """Predict per-context best codes under a fixed decoder and finite SPD metrics.

    Solve row-dependent quadratic latent regression in a sample-by-rank dual.
    No task labels or reference answers enter this numerical operation.
    """
    x, y = np.asarray(x, dtype=float), np.asarray(y, dtype=float)
    decoder, basis = np.asarray(decoder, dtype=float), np.asarray(basis, dtype=float)
    weights = np.asarray(weights, dtype=float)
    if x.ndim != 2 or y.ndim != 2 or decoder.ndim != 2 or not np.isfinite(x).all() or not np.isfinite(penalty):
        raise ValueError('invalid latent arrays')
    n, rank = len(x), len(decoder)
    if len(y) != n or np.shape(weights) != (n, len(basis)) or penalty <= 0:
        raise ValueError('invalid functional latent fit')
    roots, targets = [], []
    for i in range(n):
        transformed_decoder = metric_apply(decoder, basis, weights[i], outside)
        metric = transformed_decoder @ decoder.T
        metric = (metric + metric.T) * .5
        eig, vec = np.linalg.eigh(metric)
        if eig[0] <= 0: raise ValueError('nonpositive latent metric')
        roots.append((vec * np.sqrt(eig)) @ vec.T)
        targets.append(np.linalg.solve(metric, transformed_decoder @ y[i]))
    roots, targets = np.asarray(roots), np.asarray(targets)
    kernel = x @ x.T
    dual = np.empty((n * rank, n * rank))
    for i in range(n):
        for j in range(n):
            dual[i*rank:(i+1)*rank,j*rank:(j+1)*rank] = kernel[i,j] * roots[i] @ roots[j]
    dual.flat[::len(dual)+1] += penalty
    rhs = np.einsum('ni,nij->nj', targets, roots)
    coefficients = np.linalg.solve(dual, rhs.ravel()).reshape(n,rank)
    encoder = x.T @ np.einsum('ni,nij->nj', coefficients, roots)
    gradient = penalty * encoder
    errors = x @ encoder - targets
    for i in range(n): gradient += np.outer(x[i], errors[i] @ roots[i] @ roots[i])
    scale = np.linalg.norm(x.T @ np.einsum('ni,nij,njk->nk', targets, roots, roots))
    relative = float(np.linalg.norm(gradient) / max(scale, 1e-15))
    if relative > 1e-7: raise ValueError('functional latent normal-equation residual too large')
    return encoder, {'normal_equation_relative_residual':relative,
                     'functional_target_shift_rms':float(np.sqrt(np.mean((targets-y @ np.linalg.pinv(decoder))**2)))}


def balanced_group_basis(groups, rank):
    """Leading basis of equal-trace group covariances, without a dense covariance.

    C = mean_g(E_g.T E_g / ||E_g||_F^2). Each nonzero group receives equal
    total weight regardless of magnitude or row count. The caller defines groups.
    """
    if isinstance(rank, bool) or not isinstance(rank, (int, np.integer)) or rank < 1:
        raise ValueError('invalid basis rank')
    normalized = []; widths = set()
    for group in groups:
        values = np.asarray(group, dtype=float)
        if values.ndim != 2 or not values.size or not np.isfinite(values).all():
            raise ValueError('invalid covariance group')
        widths.add(values.shape[1])
        scale = np.max(np.abs(values))
        if scale == 0: raise ValueError('zero covariance group')
        scaled = values / scale
        normalized.append(scaled / np.linalg.norm(scaled))
    if not normalized or len(widths) != 1: raise ValueError('incompatible covariance groups')
    matrix = np.concatenate(normalized, axis=0) / np.sqrt(len(normalized))
    _, singular, vectors = np.linalg.svd(matrix, full_matrices=False)
    if rank > len(singular) or singular[rank-1] <= singular[0] * 1e-8:
        raise ValueError('collapsed balanced basis')
    basis = vectors[:rank].copy()
    for vector in basis:
        if vector[np.argmax(np.abs(vector))] < 0: vector *= -1
    coverage = [float(np.sum((group @ basis.T)**2)) for group in normalized]
    return basis, {'group_weights':[1/len(normalized)]*len(normalized),
        'group_captured_energy':coverage,'balanced_captured_energy':float(np.mean(coverage)),
        'singular_values':singular.tolist()}
