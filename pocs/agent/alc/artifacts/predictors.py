"""Frozen FP32 predictor storage, validation and numerical prediction."""
from pathlib import Path
import numpy as np
from .provenance import digest

def export_model(folder,name,values):
    path=folder/f'{name}.npz'
    values={k:np.asarray(v,dtype=np.float32) for k,v in values.items()}
    np.savez_compressed(path,allow_pickle=False,**values)
    with np.load(path,allow_pickle=False) as archive:loaded=dict(archive)
    return {'path':str(path.resolve()),'sha256':digest(path),'float32_parameters':sum(v.size for v in loaded.values()),
        'parameter_bytes':sum(v.nbytes for v in loaded.values()),'artifact_bytes':path.stat().st_size},loaded

def predict(parameters,before):
    before=np.asarray(before,dtype=np.float32)
    x=(before-parameters['input_mean'])/parameters['input_scale']
    x=np.r_[x,np.float32(1)].astype(np.float32)
    if 'raw' in parameters:return x @ parameters['raw']+parameters['target_mean']
    return (x @ parameters['encoder']) @ parameters['decoder']+parameters['target_mean']

def verify_artifact(artifact):
    path=Path(artifact['path'])
    if digest(path)!=artifact['sha256']:raise ValueError('candidate artifact changed')
    with np.load(path,allow_pickle=False) as archive:
        if any(archive[n].dtype!=np.float32 for n in archive.files):raise ValueError('candidate is not stored FP32')
        size=sum(archive[n].nbytes for n in archive.files)
    if size!=artifact['parameter_bytes']:raise ValueError('candidate size differs from stored parameters')


def load_predictor(artifact):
    verify_artifact(artifact)
    with np.load(artifact['path'], allow_pickle=False) as archive:
        return dict(archive)


def predictor_identity(parameters):
    """Identity of the stored representation, independent of archive metadata."""
    import hashlib
    import json
    h = hashlib.sha256()
    for name in sorted(parameters):
        value = np.ascontiguousarray(parameters[name])
        h.update(json.dumps([name, value.dtype.str, value.shape], separators=(',', ':')).encode())
        h.update(value.tobytes())
    return h.hexdigest()
