"""Task-independent low-rank distribution metrics and calibration controls."""
import numpy as np


def rms_perturbation(state, direction, alpha):
    state, direction = np.asarray(state, dtype=float), np.asarray(direction, dtype=float)
    if (state.ndim != 1 or state.shape != direction.shape or not state.size or
            not np.isfinite(alpha) or alpha <= 0 or not np.isfinite(state).all() or not np.isfinite(direction).all()):
        raise ValueError("invalid scale-normalized perturbation")
    norm = float(np.linalg.norm(direction))
    if norm <= 0:
        raise ValueError("zero perturbation direction")
    return alpha * float(np.linalg.norm(state)) * direction / norm


def gram_cosine(gram, i, j, floor=1e-20):
    gram = np.asarray(gram, dtype=float)
    if gram.ndim != 2 or gram.shape[0] != gram.shape[1] or not np.isfinite(gram).all() or not np.isfinite(floor) or floor <= 0:
        raise ValueError("invalid cosine Gram matrix")
    if min(gram[i, i], gram[j, j]) <= floor:
        return None
    return float(np.clip(gram[i, j] / np.sqrt(gram[i, i] * gram[j, j]), -1., 1.))


def stable_intervals(energies, adjacent_cosines, absolute_floor, relative_tolerance=0.35, cosine_minimum=0.9):
    energies, cosines = np.asarray(energies, dtype=float), np.asarray(adjacent_cosines, dtype=float)
    floor = np.asarray(absolute_floor, dtype=float)
    if (energies.ndim != 2 or energies.shape[0] < 2 or cosines.shape != (energies.shape[0] - 1, energies.shape[1]) or
            not np.isfinite(energies).all() or np.any(energies < 0) or not np.isfinite(floor).all() or np.any(floor <= 0) or
            not 0 <= relative_tolerance < 1 or not -1 <= cosine_minimum <= 1):
        raise ValueError("invalid scale stability arrays")
    intervals = []
    for start in range(len(energies) - 1):
        for end in range(start + 1, len(energies)):
            section = energies[start:end + 1]
            agreement = cosines[start:end]
            if (np.isfinite(agreement).all() and np.all(agreement >= cosine_minimum) and
                    np.all(np.ptp(section, axis=0) <= floor + relative_tolerance * np.max(section, axis=0))):
                intervals.append((start, end))
    return intervals


def rank_correlation(x, y):
    x, y = np.asarray(x, dtype=float), np.asarray(y, dtype=float)
    if x.ndim != 1 or y.shape != x.shape or len(x) < 2 or not np.isfinite(x).all() or not np.isfinite(y).all():
        raise ValueError("invalid rank observations")
    def ranks(a):
        _, inverse, count = np.unique(a, return_inverse=True, return_counts=True)
        return (np.cumsum(count) - (count + 1) / 2)[inverse]
    a, b = ranks(x), ranks(y)
    if np.std(a) == 0 or np.std(b) == 0:
        return None
    return float(np.corrcoef(a, b)[0, 1])


def fit_nonnegative_l1(feature, actual, offset=None):
    feature, actual = np.asarray(feature, dtype=float), np.asarray(actual, dtype=float)
    offset = np.zeros_like(actual) if offset is None else np.asarray(offset, dtype=float)
    if (feature.ndim != 1 or not feature.size or actual.shape != feature.shape or offset.shape != feature.shape or
            any(not np.isfinite(a).all() for a in (feature, actual, offset)) or np.any(feature < 0) or np.any(actual < 0)):
        raise ValueError("invalid absolute-error calibration")
    keep = feature > 1e-30
    if not keep.any():
        return 0.
    ratio, weights = (actual[keep] - offset[keep]) / feature[keep], feature[keep]
    if not np.isfinite(ratio).all():
        raise ValueError("non-finite absolute-error calibration")
    order = np.argsort(ratio, kind="stable")
    index = np.searchsorted(np.cumsum(weights[order]), weights.sum() / 2)
    return max(0., float(ratio[order[index]]))


def project_error(basis, gram, error):
    basis, gram, error = [np.asarray(a, dtype=float) for a in (basis, gram, error)]
    if (basis.ndim != 2 or gram.ndim != 2 or error.ndim != 1 or basis.shape[0] != error.size or
            gram.shape != (basis.shape[1], basis.shape[1]) or not basis.shape[1] or
            any(not np.isfinite(a).all() for a in (basis, gram, error)) or
            not np.allclose(basis.T @ basis, np.eye(basis.shape[1]), atol=1e-6) or
            not np.allclose(gram, gram.T, atol=1e-10, rtol=1e-8)):
        raise ValueError("invalid projected metric inputs")
    if np.linalg.eigvalsh(gram).min() < -1e-8 * max(1., float(np.linalg.norm(gram))):
        raise ValueError("indefinite sensitivity metric")
    coefficients = error @ basis
    projected = max(0., float(coefficients @ gram @ coefficients) / 2)
    outside = float(np.sum((error - basis @ coefficients) ** 2))
    return projected, outside


def fit_nonnegative_scale(feature, actual, offset=None):
    feature, actual = np.asarray(feature, dtype=float), np.asarray(actual, dtype=float)
    offset = np.zeros_like(actual) if offset is None else np.asarray(offset, dtype=float)
    if (feature.ndim != 1 or feature.size == 0 or actual.shape != feature.shape or offset.shape != feature.shape or
            any(not np.isfinite(a).all() for a in (feature, actual, offset)) or
            np.any(feature < 0) or np.any(actual < 0) or np.any(offset < 0)):
        raise ValueError("invalid nonnegative calibration inputs")
    denominator = float(feature @ feature)
    return max(0., float(feature @ (actual - offset)) / denominator) if denominator > 1e-30 else 0.


def prediction_error(predicted, actual, floor):
    predicted, actual = np.asarray(predicted, dtype=float), np.asarray(actual, dtype=float)
    if (predicted.shape != actual.shape or predicted.ndim != 1 or not predicted.size or
            not np.isfinite(floor) or floor <= 0 or any(not np.isfinite(a).all() or np.any(a < 0) for a in (predicted, actual))):
        raise ValueError("invalid metric evaluation inputs")
    return float(np.mean(np.abs(predicted - actual) / (actual + floor)))
