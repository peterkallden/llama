"""Warm continual residual training on imported contexts with a frozen reference model."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import numpy as np
from artifacts.predictors import export_model, predict
from artifacts.provenance import digest, snapshot_sources, verify_bindings, verify_sources, write, snapshot_model_presentation, execution_libraries
from learning.sideband import ContinualSideband
from runtime.material_training import reference_cases
from runtime.reference_learning import observations_from_capture


def files(root):
    return {str(path): digest(path) for path in sorted(root.rglob('*')) if path.is_file()}


def register(args):
    if any((folder/"invalid-study.json").exists() for folder in (args.prior,args.prior.parent)):
        raise ValueError("invalid diagnostic study cannot seed learning")
    if not 1 <= args.max_prompt_tokens <= 4096:
        raise ValueError("max_prompt_tokens must be in 1..4096")
    if set(args.train_group) & set(args.evaluation_group): raise ValueError('source families overlap')
    partitions = {**{group: 'train' for group in args.train_group}, **{group: 'evaluation' for group in args.evaluation_group}}
    selection = None if args.case_selection is None else json.loads(args.case_selection.read_text())
    cases, coverage = reference_cases(args.material, partitions, tool_output_format=args.tool_output_format, case_selection=selection, tool_schema_source=args.tool_schema_source)
    prior = ContinualSideband(args.prior); state = prior.store.state(); config = prior.store.config()
    snapshot = prior.open_request()
    if digest(args.model) != config['binding']['model_sha256']: raise ValueError('teacher differs from existing sideband')
    if args.batch_size < 1 or args.batch_size > config['max_pending']: raise ValueError('batch size exceeds learner input capacity')
    root = args.output; root.mkdir(parents=True, exist_ok=False)
    (root / 'cases.jsonl').write_text(''.join(json.dumps(case, allow_nan=False) + '\n' for case in cases))
    bindings = {str(args.material / name): digest(args.material / name) for name in ('manifest.json', 'material.jsonl')}
    bindings.update(files(args.prior))
    bindings.update(snapshot_model_presentation(root))
    bindings.update(execution_libraries(args.binary))
    if args.case_selection is not None: bindings[str(args.case_selection)] = digest(args.case_selection)
    sources = snapshot_sources(root)
    write(root / 'protocol.json', {'schema': 'alc-material-residual-training.v1', 'sources': sources,
        'material': str(args.material), 'prior': str(args.prior), 'prior_version': snapshot.version,
        'prior_current_sha256': state['current_sha256'], 'prior_config': config,
        'model': str(args.model), 'model_sha256': config['binding']['model_sha256'],
        'binary': str(args.binary), 'binary_sha256': digest(args.binary), 'input_bindings': bindings,
        'cases_sha256': digest(root / 'cases.jsonl'), 'partitions': partitions, 'coverage': coverage,
        'batch_size': args.batch_size, 'max_prompt_tokens': args.max_prompt_tokens, 'context_size': args.max_prompt_tokens,
        'gpu_layers': args.gpu_layers, 'cache_type': 'f16',
        'learning': 'clone one prior learner with its exact replay/RNG; one pass over source-sorted train contexts; same-execution FFN residual targets',
        'capture': 'shared agent tool presentation and full model chat template; fixed template time; thinking disabled; endpoint activations; unmodified frozen teacher',
        'evaluation': 'geometric residual MSE only; source-family held-out contexts never ingested; no semantic/functional gain claim',
        'later_work': ['positive-only objectives', 'positive-negative objectives', 'capacity growth', 'downstream functional evaluation'],
        'alc_topology': 'single_shared', 'production_eligible': False})
    write(root / 'registration.json', {'protocol_sha256': digest(root / 'protocol.json')})
    print('Registered material training', coverage['train_contexts'], 'train /', coverage['evaluation_contexts'], 'held out', flush=True)


def unchanged(root, protocol):
    if digest(root / 'protocol.json') != json.loads((root / 'registration.json').read_text())['protocol_sha256']:
        raise ValueError('registered training protocol changed')
    verify_sources(protocol['sources']); verify_bindings(protocol['input_bindings'])
    verify_bindings({protocol['model']: protocol['model_sha256'], protocol['binary']: protocol['binary_sha256'],
                     str(root / 'cases.jsonl'): protocol['cases_sha256']})


def residual_metrics(parameters, cohorts):
    result = {}
    for name, rows in cohorts.items():
        errors = [float(np.mean((predict(parameters, row['before']).astype(float) -
            (np.asarray(row['after'], dtype=float) - np.asarray(row['before'], dtype=float))) ** 2)) for row in rows]
        result[name] = {'observations': len(rows), 'mean_residual_mse': float(np.mean(errors)), 'max_residual_mse': max(errors)}
    return result


def run(root):
    protocol = json.loads((root / 'protocol.json').read_text()); unchanged(root, protocol)
    (root / 'execution-started').mkdir(exist_ok=False)
    common = [protocol['binary'], '-m', protocol['model'], '-t', '8', '-c', str(protocol['context_size']),
        '-ngl', protocol['gpu_layers'], '-ctk', 'f16', '-ctv', 'f16', '--log-verbosity', '3',
        '--alc-cases', str(root / 'cases.jsonl'), '--alc-endpoint-only', '--alc-chat',
        '--alc-max-prompt-tokens', str(protocol['max_prompt_tokens'])]
    with (root / 'preflight.log').open('w') as log:
        subprocess.run([*common, '--alc-output', str(root / 'preflight.jsonl'), '--alc-preflight', '--alc-disabled'],
            check=True, stdout=log, stderr=subprocess.STDOUT)
    preflight = [json.loads(line) for line in (root / 'preflight.jsonl').read_text().splitlines()]
    counts = [row['tokens'] for row in preflight if row['kind'] == 'tokenization']
    if len(counts) != sum(protocol['coverage'][name] for name in ('train_contexts', 'evaluation_contexts')):
        raise ValueError('incomplete input preflight')
    print('Full-context preflight passed; maximum tokens', max(counts), flush=True)
    command = [sys.executable, str(Path(__file__).with_name('run_experiment.py')), protocol['binary'], protocol['model'],
        str(root / 'capture'), '--cases', str(root / 'cases.jsonl'), '--capture-only', '--endpoint-only', '--chat',
        '--max-prompt-tokens', str(protocol['max_prompt_tokens']), '--context-size', str(protocol['context_size']),
        '--gpu-layers', protocol['gpu_layers']]
    subprocess.run(command, check=True, env=os.environ.copy())
    logits = []
    for name in ('disabled', 'observed'):
        logits.append({row['scenario']: row['values'] for row in map(json.loads, (root / f'capture/{name}.jsonl').read_text().splitlines()) if row['kind'] == 'logits'})
    if logits[0] != logits[1]: raise ValueError('disabled/observed teacher logits differ')
    layer = protocol['prior_config']['binding']['layer']
    binding, training = observations_from_capture(root / 'capture', layer, model_sha256=protocol['model_sha256'], split='train')
    _, held_out = observations_from_capture(root / 'capture', layer, model_sha256=protocol['model_sha256'], split='evaluation')
    if binding != protocol['prior_config']['binding']: raise ValueError('FFN reference binding differs from prior')
    print('Fresh original-reference FFN pairs verified', len(training), '/', len(held_out), flush=True)
    prior_root = Path(protocol['prior']); learner_root = root / 'learner'
    shutil.copytree(prior_root, learner_root)
    for original, sha in files(prior_root).items():
        if digest(learner_root / Path(original).relative_to(prior_root)) != sha: raise ValueError('prior snapshot copy changed')
    verify_bindings(protocol['input_bindings'])
    learner = ContinualSideband(learner_root); pinned = learner.open_request()
    original = {name: array.copy() for name, array in pinned.parameters.items()}
    _, _, replay = learner._version(learner.store.state())
    cohorts = {'train': training, 'held_out': held_out, 'prior_replay': replay['observations']}
    frozen, _ = export_model(root, 'frozen-prior', original)
    history = [{'step': 0, 'version': pinned.version, 'status': learner.status(), 'metrics': residual_metrics(original, cohorts)}]
    for start in range(0, len(training), protocol['batch_size']):
        batch = training[start:start + protocol['batch_size']]; begun = time.perf_counter()
        if learner.observe(batch) != len(batch): raise ValueError('fresh references were not admitted exactly once')
        version = learner.update(); request = learner.open_request()
        for name in ('input_mean', 'input_scale', 'target_mean', 'decoder'):
            if name in original: np.testing.assert_array_equal(request.parameters[name], original[name])
        if learner.status()['parameter_bytes'] != protocol['prior_config']['parameter_bytes']: raise ValueError('sideband grew')
        step = len(history); folder = root / 'checkpoints' / str(step); folder.mkdir(parents=True)
        artifact, _ = export_model(folder, 'parameters', dict(request.parameters))
        history.append({'step': step, 'version': version, 'fresh_observations': len(batch),
            'elapsed_update_seconds': time.perf_counter() - begun, 'status': learner.status(), 'artifact': artifact,
            'metrics': residual_metrics(request.parameters, cohorts)})
        print('Published', version, 'with', len(batch), 'new references', flush=True)
    for name in original: np.testing.assert_array_equal(pinned.parameters[name], original[name])
    reopened = ContinualSideband(learner_root).open_request()
    for name in original: np.testing.assert_array_equal(reopened.parameters[name], learner.open_request().parameters[name])
    unchanged(root, protocol)
    write(root / 'results.json', {'schema': 'alc-material-residual-training-results.v1',
        'protocol_sha256': digest(root / 'protocol.json'), 'history': history, 'frozen_prior': frozen,
        'capture': {'disabled_observed_identical': True, 'max_prompt_tokens_observed': max(counts),
                    'observed_sha256': digest(root / 'capture/observed.jsonl')},
        'held_out_never_ingested': True, 'old_snapshot_unchanged': True, 'original_model_unchanged': True,
        'one_shared_learner': True, 'production_eligible': False})
    print('Material residual training complete', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__); commands = parser.add_subparsers(dest='command', required=True)
    registration = commands.add_parser('register')
    for name in ('material', 'prior', 'model', 'binary', 'output'): registration.add_argument(name, type=lambda s: Path(s).resolve())
    registration.add_argument('--train-group', action='append', required=True)
    registration.add_argument('--evaluation-group', action='append', required=True)
    registration.add_argument('--batch-size', type=int, default=4)
    registration.add_argument('--max-prompt-tokens', type=int, default=2048)
    registration.add_argument('--gpu-layers', default='auto')
    registration.add_argument('--tool-output-format', choices=['dsl'])
    registration.add_argument('--tool-schema-source', choices=['builtin_catalog'])
    registration.add_argument('--case-selection', type=lambda s: Path(s).resolve())
    execution = commands.add_parser('run'); execution.add_argument('output', type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    if args.command == 'register': register(args)
    else: run(args.output)
