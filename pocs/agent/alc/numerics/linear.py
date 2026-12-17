"""Task-independent linear fitting and representation statistics."""
import numpy as np

def ridge(x, y, penalty=1e-2):
    """Centered by caller; use the smaller primal or dual system."""
    if x.shape[0] < x.shape[1]:
        return x.T @ np.linalg.solve(x @ x.T + penalty * np.eye(len(x)), y)
    return np.linalg.solve(x.T @ x + penalty * np.eye(x.shape[1]), x.T @ y)

def fit_linear_dynamics(x, target, method="ridge", penalty=1e-2, rcond=1e-8):
    """Fit centered, normalized inputs to caller-defined latent targets."""
    x, target = np.asarray(x), np.asarray(target)
    if (x.ndim != 2 or target.ndim != 2 or x.shape[0] != target.shape[0] or
            min(*x.shape, *target.shape) <= 0 or not np.isfinite(x).all() or not np.isfinite(target).all()):
        raise ValueError("invalid linear dynamics training arrays")
    if method == "ridge" and np.isfinite(penalty) and penalty > 0:
        encoder = ridge(x, target, penalty)
    elif method == "minimum_norm" and np.isfinite(rcond) and rcond > 0:
        encoder = np.linalg.lstsq(x, target, rcond=rcond)[0]
    else:
        raise ValueError("invalid linear dynamics solver configuration")
    if not np.isfinite(encoder).all():
        raise ValueError("non-finite linear dynamics fit")
    return encoder, np.eye(target.shape[1])

def predict_dynamics(before, candidate):
    """Predict target vectors; the caller owns model binding and target semantics."""
    before = np.asarray(before)
    xm, ym = np.asarray(candidate["input_mean"]), np.asarray(candidate["target_mean"])
    encoder, predictor, decoder = [np.asarray(candidate[key]) for key in ("encoder", "predictor", "decoder")]
    scale = candidate["input_scale"]
    if (before.ndim not in (1, 2) or xm.ndim != 1 or ym.ndim != 1 or
            encoder.ndim != 2 or predictor.ndim != 2 or decoder.ndim != 2 or
            before.shape[-1] != len(xm) or encoder.shape[0] != len(xm) or
            encoder.shape[1] != predictor.shape[0] or predictor.shape[1] != decoder.shape[0] or decoder.shape[1] != len(ym) or
            not np.isscalar(scale) or not np.isfinite(scale) or scale <= 0 or
            any(not np.isfinite(a).all() for a in (before, xm, ym, encoder, predictor, decoder))):
        raise ValueError("invalid dynamics prediction arrays")
    result = ((before - xm) / scale) @ encoder @ predictor @ decoder + ym
    if not np.isfinite(result).all():
        raise ValueError("non-finite dynamics prediction")
    return result

def effective_rank(values):
    power = np.asarray(values) ** 2
    if power.sum() <= 1e-20:
        return 0.0
    p = power[power > 0] / power.sum()
    return float(np.exp(-(p * np.log(p)).sum()))

def representation_stats(values):
    centered = values - values.mean(axis=0)
    return {"effective_rank": effective_rank(np.linalg.svd(centered, compute_uv=False)),
            "mean_coordinate_variance": float((centered ** 2).mean())}

def prediction_loss_gradients(x, target, encoder, predictor, readout=None):
    z = x @ encoder
    predicted = z @ predictor
    if readout is not None:
        predicted = predicted @ readout
    difference = predicted - target
    error = difference * (2 / target.size)
    if readout is not None:
        error = error @ readout.T
    return float((difference ** 2).mean()), (x.T @ (error @ predictor.T), z.T @ error)

def learn(x, target, rank, seed, epochs=200, readout=None, trace=None):
    """Train linear student E and P against a fixed, whitened PCA teacher."""
    rng = np.random.default_rng(seed)
    encoder = rng.normal(size=(x.shape[1], rank)) / np.sqrt(x.shape[1])
    predictor = np.eye(rank)
    moments = [np.zeros_like(encoder), np.zeros_like(predictor)]
    variances = [np.zeros_like(encoder), np.zeros_like(predictor)]
    for step in range(1, epochs + 1):
        loss, gradients = prediction_loss_gradients(x, target, encoder, predictor, readout)
        if trace is not None and (step == 1 or step % 25 == 0 or step == epochs):
            trace.append({"step_before_update": step, "loss": loss})
        for i, parameter in enumerate((encoder, predictor)):
            moments[i] = 0.9 * moments[i] + 0.1 * gradients[i]
            variances[i] = 0.999 * variances[i] + 0.001 * gradients[i] ** 2
            parameter -= 0.003 * (moments[i] / (1 - 0.9 ** step)) / (
                np.sqrt(variances[i] / (1 - 0.999 ** step)) + 1e-8)
    if not np.isfinite(encoder).all() or not np.isfinite(predictor).all():
        raise ValueError("non-finite trained parameters")
    return encoder, predictor
