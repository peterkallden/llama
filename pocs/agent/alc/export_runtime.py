#!/usr/bin/env python3
"""Export one published learner snapshot for explicit native activation.

This never activates the artifact and never writes to the original model.
"""
import argparse
import hashlib
import json
from pathlib import Path
import numpy as np
from artifacts.sideband_store import atomic_json
from learning.sideband import ContinualSideband, validate_parameters


def export_runtime(store, output):
    learner = ContinualSideband(store)
    with learner.store.locked():
        state = learner.store.state()
        version = state['current']
        if version not in state['published']:
            raise ValueError('runtime export requires a published version')
        parameters, manifest, _ = learner._version(state)
        binding = learner.store.config()['binding']
    width, rank = validate_parameters(parameters)
    if rank is None:
        raise ValueError('native runtime currently requires a factorized predictor')
    if binding['architecture'] != 'qwen2' or width > 16384 or rank > width or width*rank > 4*1024*1024:
        raise ValueError('unsupported native runtime binding or parameter budget')
    # Python matrices are [input, output]; GGML storage is [output][input].
    enc = parameters['encoder']
    values = {
        'input_mean': parameters['input_mean'],
        'input_scale': parameters['input_scale'].reshape(1),
        'encoder': enc[:-1].T,
        'encoder_bias': enc[-1],
        'decoder': parameters['decoder'].T,
        'target_mean': parameters['target_mean'],
    }
    doc = {'schema': 'alc-runtime.v1', 'version': version, 'binding': binding,
           'rank': rank, 'source_parameters_sha256': manifest['artifact']['sha256'],
           'parameters': {key: np.asarray(value, dtype=np.float32).reshape(-1).tolist()
                          for key, value in values.items()}}
    output = Path(output)
    if len(json.dumps(doc, indent=2, allow_nan=False).encode())+1 > 64*1024*1024:
        raise ValueError('runtime artifact exceeds 64 MiB')
    output.parent.mkdir(parents=True, exist_ok=True)
    # Deployment destinations must not replace a learner/model artifact.
    if output.exists():
        raise FileExistsError('runtime export destination already exists')
    atomic_json(output, doc)
    return {'version': version, 'artifact': str(output.resolve()),
            'artifact_sha256': hashlib.sha256(output.read_bytes()).hexdigest(),
            'parameter_bytes': sum(value.nbytes for value in values.values())}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--store', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    print(json.dumps(export_runtime(args.store, args.output), indent=2))
