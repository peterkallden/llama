"""Append training-derived output directions without changing existing axes."""
import numpy as np


def grow_compact(parameters, corrections, max_new_dimensions, max_parameter_bytes, relative_tolerance=1e-6):
    if 'raw' in parameters: raise ValueError('growth requires a compact predictor')
    encoder = np.asarray(parameters['encoder']); decoder = np.asarray(parameters['decoder'])
    if (encoder.ndim != 2 or decoder.ndim != 2 or encoder.shape != (decoder.shape[1]+1, len(decoder))
            or not len(decoder) or len(decoder)>decoder.shape[1] or any(np.asarray(v).dtype != np.float32 or not np.isfinite(v).all() for v in parameters.values())):
        raise ValueError('invalid compact parameters')
    targets = np.asarray(corrections, dtype=float)
    if (targets.ndim != 2 or not len(targets) or targets.shape[1] != decoder.shape[1] or not np.isfinite(targets).all()
            or type(max_new_dimensions) is not int or max_new_dimensions < 0
            or type(max_parameter_bytes) is not int or not np.isfinite(relative_tolerance) or not 0 < relative_tolerance < 1):
        raise ValueError('invalid growth observations or limits')
    result = {k: v.copy() for k,v in parameters.items()}
    size = sum(v.nbytes for v in result.values()); width = decoder.shape[1]
    if max_parameter_bytes < size: raise ValueError('growth budget is below parent size')
    _, singular, vt = np.linalg.svd(decoder.astype(float), full_matrices=False)
    if singular[-1] <= singular[0]*1e-8: raise ValueError('collapsed parent decoder')
    outside = targets - (targets @ vt.T) @ vt
    _, values, axes = np.linalg.svd(outside, full_matrices=False)
    # Compare against the original signal, not roundoff-sized outside energy.
    scale = float(np.linalg.norm(targets, ord=2))
    available = int(np.sum(values > relative_tolerance * scale)) if scale else 0
    per_axis = 4*(2*width+1)
    added = min(available, max_new_dimensions, width-len(decoder), (max_parameter_bytes-size)//per_axis)
    if added:
        axes = axes[:added].copy()
        for row in axes:
            if row[np.argmax(np.abs(row))] < 0: row *= -1
        result['decoder'] = np.r_[decoder, axes.astype(np.float32)]
        result['encoder'] = np.c_[encoder, np.zeros((width+1,added), dtype=np.float32)]
    return result, {'parent_rank':len(decoder),'added_dimensions':added,'rank':len(decoder)+added,
        'parent_parameter_bytes':size,'parameter_bytes':sum(v.nbytes for v in result.values()),
        'max_parameter_bytes':max_parameter_bytes,'relative_tolerance':relative_tolerance,
        'outside_singular_values':values.tolist(), 'initialization':'old axes retained, new encoder columns zero'}
