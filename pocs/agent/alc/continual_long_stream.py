"""Registered longer continual study; task fixtures stay outside the learner."""
import argparse
import json
from pathlib import Path
import time
import numpy as np
from artifacts.captures import read_reference_capture
from artifacts.predictors import export_model, verify_artifact
from artifacts.provenance import digest, snapshot_sources, verify_bindings, verify_sources, write
from calibration_cases import fixtures, verify
from calibration_validation import capture
from continual_stream import bind_inputs
from evaluation.answers import audit_cases, endpoint_choices
from evaluation.records import verified_report
from evaluation.representations import evaluate_batches
from learning.sideband import ContinualSideband
from representation_evaluation import probe_geometric
from runtime.native_process import run_probes
from runtime.probe_protocol import prepare_probe
from runtime.reference_learning import observations_from_capture

METHODS = ('no_replay', 'replay')


def study_cases(updates=12, batch_size=8):
    if type(updates) is not int or updates < 4 or updates > 64:
        raise ValueError('updates must be between 4 and 64')
    if type(batch_size) is not int or not 1 <= batch_size <= 16:
        raise ValueError('batch size must be between 1 and 16')
    # Separate numeric ranges; reuse authored task families, never learner logic.
    groups = fixtures((('train', updates * batch_size, 10000), ('evaluation', 32, 20000)))
    for role, cases in groups.items():
        for case in cases:
            case['scenario'] = 'long-stream-' + case['scenario']
            verify(case)
    return groups


def native_waves(updates):
    # identity + frozen + two methods * four checkpoints = ten arms (<12).
    return [list(range(start, min(start + 4, updates + 1))) for start in range(1, updates + 1, 4)]


def register(args):
    root = args.output
    parent = json.loads((args.measurements / 'protocol.json').read_text())
    lock = json.loads((args.learners / 'learner-lock.json').read_text())
    groups = study_cases(args.updates, args.batch_size)
    old_cases = [json.loads(line) for role in ('train', 'calibration', 'evaluation')
                 for line in (args.measurements / f'{role}-cases.jsonl').read_text().splitlines()]
    if {r['text'] for r in old_cases} & {r['text'] for rows in groups.values() for r in rows}:
        raise ValueError('new prompts overlap source study')
    bases = {key: lock[f'{key}:r8']['geometry'] for key in parent['scopes']}
    for artifact in bases.values():
        verify_artifact(artifact)
    root.mkdir(parents=True, exist_ok=False)
    cases = {}
    # Capture and native protocol bounds are respected without changing labels.
    for role, rows in groups.items():
        for start in range(0, len(rows), 32):
            name = f'{role}-{start // 32:02}'
            path = root / f'{name}-cases.jsonl'
            path.write_text(''.join(json.dumps(row) + '\n' for row in rows[start:start + 32]))
            cases[name] = digest(path)
    bound = {str(path): digest(path) for path in (args.measurements / 'protocol.json', args.learners / 'learner-lock.json')}
    old_bindings = {}
    for key in parent['scopes']:
        config = next(c for c in parent['configs'] if key.startswith(c['tag'] + '-L'))
        data = bind_inputs(args.measurements, parent, config, key, 'old')
        bound.update(data['bindings']); old_bindings[key] = data['binding']
    protocol = {'schema': 'alc-long-stream-protocol.v1', 'sources': snapshot_sources(root),
        'measurements': str(args.measurements), 'configs': parent['configs'], 'scopes': parent['scopes'],
        'base_artifacts': bases, 'old_bindings': old_bindings, 'input_bindings': bound, 'cases': cases,
        'updates': args.updates, 'batch_size': args.batch_size, 'replay_capacity': 16,
        'replay_sample': args.batch_size, 'max_versions': 4, 'seed': 113,
        'mean_loss_prior_strength': .00125, 'native_waves': native_waves(args.updates),
        'binaries': {name: {'path': str(args.bin / name), 'sha256': digest(args.bin / name)}
                     for name in ('llama-alc-observe', 'llama-alc-functional')},
        'ordering': 'authored file order; no answer/error selection; all checkpoints retained externally',
        'independence': 'new numeric contexts in existing task families, disjoint from supplied previous study; not new task-family generalization',
        'evaluation': 'old fitting references, all stream contexts with seen/future labels, untouched evaluation32; every checkpoint',
        'selection': 'none; all outcomes and concrete answers reported; no production acceptance policy',
        'production_eligible': False}
    write(root / 'protocol.json', protocol)
    write(root / 'registration.json', {'protocol_sha256': digest(root / 'protocol.json')})
    print('Registered longer study; no new model execution', root, flush=True)


def check(root, protocol):
    receipt = json.loads((root / 'registration.json').read_text())
    if digest(root / 'protocol.json') != receipt['protocol_sha256']:
        raise ValueError('registered protocol changed')
    verify_sources(protocol['sources'])
    verify_bindings(protocol['input_bindings'])
    verify_bindings({str(root / f'{role}-cases.jsonl'): sha for role, sha in protocol['cases'].items()})
    verify_bindings({item['path']: item['sha256'] for item in protocol['binaries'].values()})
    verify_bindings({c['model']: c['model_sha256'] for c in protocol['configs']})
    for artifact in protocol['base_artifacts'].values():
        verify_artifact(artifact)


def advance(learner, rows, archive, step):
    """Exercise restart, pin, prepare/publish and exact rollback off the live path."""
    previous = learner.open_request()
    before_state = learner.store.state()
    if learner.observe(rows) != len(rows):
        raise ValueError('stream admission mismatch')
    start = time.perf_counter()
    version = learner.prepare_update()
    if learner.open_request().version != previous.version:
        raise ValueError('prepared update became active early')
    learner.publish(version)
    learner = ContinualSideband(learner.store.root)
    current = learner.open_request()
    published_state = learner.store.state()
    _, manifest, replay = learner._version(published_state)
    learner.rollback(previous.version, expected_current=version)
    restored = learner.open_request()
    for name in previous.parameters:
        np.testing.assert_array_equal(restored.parameters[name], previous.parameters[name])
    _, _, old_replay = learner._version(learner.store.state())
    _, _, expected_replay = learner._version(before_state)
    if old_replay != expected_replay:
        raise ValueError('rollback changed replay/RNG state')
    learner.rollback(version, expected_current=previous.version)
    if learner.store.state() != published_state:
        raise ValueError('rollback roundtrip changed active state')
    for name in current.parameters:
        np.testing.assert_array_equal(learner.open_request().parameters[name], current.parameters[name])
    for name in ('input_mean', 'input_scale', 'target_mean', 'decoder'):
        if name in current.parameters:
            np.testing.assert_array_equal(current.parameters[name], previous.parameters[name])
    # Research archive is separate from the bounded operational version store.
    archive.mkdir(parents=True, exist_ok=False)
    artifact, _ = export_model(archive, 'parameters', dict(current.parameters))
    write(archive / 'version.json', manifest)
    write(archive / 'replay.json', replay)
    status = learner.status()
    if len(status['retained_versions']) > status['config']['max_versions']:
        raise ValueError('operational version budget exceeded')
    return artifact, {'step': step, 'version': version, 'status': status, 'training': manifest['diagnostics'],
                      'update_and_lifecycle_seconds': time.perf_counter() - start,
                      'restart_pin_publication_rollback_checked': True}


def temporal_summary(groups, order, updates, batch_size):
    """Pool stream shards by exposure, with each context/token counted once."""
    output = {}
    for step in range(updates + 1):
        output[str(step)] = {}
        seen = set(order[:step * batch_size]); future = set(order[step * batch_size:])
        next_batch = set(order[step * batch_size:(step + 1) * batch_size])
        for cohort in ('old', 'seen', 'future', 'next_batch', 'held_out'):
            output[str(step)][cohort] = {}
            for method in ('frozen', *METHODS):
                arm = 'frozen' if method == 'frozen' or step == 0 else f'{method}_s{step}'
                rows = {}; geometric = {}; expected = {}
                for role, waves in groups.items():
                    if cohort == 'old' and role != 'old': continue
                    if cohort == 'held_out' and not role.startswith('evaluation-'): continue
                    if cohort in ('seen', 'future', 'next_batch') and not role.startswith('train-'): continue
                    selected = {'seen': seen, 'future': future, 'next_batch': next_batch}.get(cohort)
                    for report, geometry in waves:
                        if arm not in geometry: continue
                        for row in report['comparisons']:
                            scenario = row['scenario']
                            if row['arm'] != arm or (selected is not None and scenario not in selected): continue
                            identity = (scenario, row['step'])
                            if identity in rows and rows[identity] != row: raise ValueError('inconsistent repeated frozen context')
                            rows[identity] = row
                            expected[scenario] = report['reference_tasks'][scenario]['expected_choice']
                        for row in geometry[arm]:
                            if selected is None or row['scenario'] in selected: geometric[row['scenario']] = row['residual_mse']
                if not rows:
                    output[str(step)][cohort][method] = {'contexts': 0}; continue
                first = [r for (scenario, token), r in rows.items() if token == 0]
                continuation = [r for (scenario, token), r in rows.items() if token > 0]
                output[str(step)][cohort][method] = {
                    'contexts': len(first), 'correct': sum(r['candidate_choice'] == expected[r['scenario']] for r in first),
                    'endpoint_kl': float(np.mean([r['kl_reference_to_candidate'] for r in first])),
                    'continuation_kl': float(np.mean([r['kl_reference_to_candidate'] for r in continuation])),
                    'max_kl': max(r['kl_reference_to_candidate'] for r in rows.values()),
                    'geometric_mse': float(np.mean(list(geometric.values())))}
    return output


def run(root):
    protocol = json.loads((root / 'protocol.json').read_text()); check(root, protocol)
    # Refuse ambiguous restart/overwrite; failed outputs remain available for diagnosis.
    (root / 'execution-started').mkdir(exist_ok=False)
    captures = {}; bound = {}; cases = {}
    for role in protocol['cases']:
        cases[role] = {r['scenario']: r for r in map(json.loads, (root / f'{role}-cases.jsonl').read_text().splitlines())}
    for config in protocol['configs']:
        for role in cases:
            cap = capture(root, config, role, protocol['binaries'])
            captures[config['tag'], role] = cap
            bound.update({str(cap / name): digest(cap / name) for name in ('observed.jsonl', 'provenance.json')})
    source = Path(protocol['measurements']); parent = json.loads((source / 'protocol.json').read_text())
    datasets = {}; checkpoints = {}; history = {}
    for key in protocol['scopes']:
        config = next(c for c in protocol['configs'] if key.startswith(c['tag'] + '-L'))
        layer = int(key.rsplit('-L', 1)[1]); old = bind_inputs(source, parent, config, key, 'old')
        datasets[key] = {'old': old}; stream = []
        for role in cases:
            cap = captures[config['tag'], role]
            reference = read_reference_capture(cap, layer, config['model_sha256'])
            endpoints = endpoint_choices(cap / 'observed.jsonl', cases[role], verify)
            datasets[key][role] = {'reference': reference, 'cases': cases[role], 'endpoints': endpoints}
            if role.startswith('train-'):
                binding, rows = observations_from_capture(cap, layer, model_sha256=config['model_sha256'])
                if binding != old['binding']: raise ValueError('reference binding changed')
                lookup = {r['source']['scenario']: r for r in rows}
                stream.extend(lookup[s] for s in cases[role])
        if len(stream) != protocol['updates'] * protocol['batch_size']: raise ValueError('incomplete stream')
        checkpoints[key] = {'frozen': protocol['base_artifacts'][key]}; history[key] = {}
        for method in METHODS:
            sample = 0 if method == 'no_replay' else protocol['replay_sample']
            learner = ContinualSideband.create(root / f'{key}-{method}', protocol['base_artifacts'][key], old['binding'], old['observations'],
                replay_capacity=protocol['replay_capacity'], replay_sample=sample, max_pending=protocol['batch_size'],
                max_versions=protocol['max_versions'], seed=protocol['seed'],
                penalty=protocol['mean_loss_prior_strength'] * (protocol['batch_size'] + sample))
            history[key][method] = []
            for step in range(1, protocol['updates'] + 1):
                size = protocol['batch_size']; batch = stream[(step - 1) * size:step * size]
                artifact, event = advance(learner, batch, root / 'checkpoints' / key / method / str(step), step)
                if artifact['parameter_bytes'] != protocol['base_artifacts'][key]['parameter_bytes']: raise ValueError('predictor grew')
                checkpoints[key][f'{method}_s{step}'] = artifact; history[key][method].append(event)
        print('Locked all longer-stream checkpoints', key, flush=True)
    write(root / 'checkpoint-lock.json', checkpoints); write(root / 'learning-history.json', history)
    bound.update({a['path']: a['sha256'] for group in checkpoints.values() for a in group.values()})
    bound.update({str(root / f'{key}-{method}/STATE.json'): digest(root / f'{key}-{method}/STATE.json') for key in checkpoints for method in METHODS})
    write(root / 'inference-lock.json', bound)
    summaries = {}; controls = {}; measured = {}
    for key, groups in datasets.items():
        config = next(c for c in protocol['configs'] if key.startswith(c['tag'] + '-L')); layer = int(key.rsplit('-L', 1)[1])
        summaries[key] = {}; measured[key] = {}
        for role, data in groups.items():
            summaries[key][role] = {}; measured[key][role] = []
            endpoints = data['report']['reference_tasks'] if role == 'old' else data['endpoints']
            partition = next(iter(data['cases'].values()))['split']
            for wave, steps in enumerate(protocol['native_waves']):
                arms = {'frozen': checkpoints[key]['frozen']}
                arms.update({f'{method}_s{step}': checkpoints[key][f'{method}_s{step}'] for step in steps for method in METHODS})
                folder = root / f'evaluation-{key}-{role}-w{wave}'; folder.mkdir()
                manifest = prepare_probe(folder, config, layer, data['reference'], data['cases'], arms, endpoints, scoring_partitions=(partition,))
                run_probes(Path(protocol['binaries']['llama-alc-functional']['path']), folder, manifest, endpoints, config['gpu_layers'], config['cache_type'])
                report = verified_report(folder, protocol)
                if any(r['logit_max_abs'] != 0 for r in report['checkpoints'] + report['replay_checks']): raise ValueError('reference control failed')
                control = [{k: v for k, v in r.items()} for r in report['comparisons'] if r['arm'] in ('identity', 'frozen')]
                control_key = key + ':' + role
                if control_key in controls and controls[control_key] != control: raise ValueError('reference/frozen wave drift')
                controls[control_key] = control
                if role == 'old':
                    if report['execution_metadata'] != data['report']['execution_metadata']:
                        raise ValueError('cached reference execution conditions changed')
                    cached = {(r['scenario'], r['arm'], r['step']): r for r in data['report']['comparisons']}
                    for row in control:
                        prior = cached[row['scenario'], 'pca_r8' if row['arm'] == 'frozen' else 'identity', row['step']]
                        if {k: v for k, v in row.items() if k != 'arm'} != {k: v for k, v in prior.items() if k != 'arm'}:
                            raise ValueError('cached old-cohort frozen outputs changed')
                geometry = probe_geometric(folder / 'probes.jsonl', arms)
                measured[key][role].append((report, geometry))
                frontiers = {}
                for step in steps:
                    selected = {name: artifact for name, artifact in arms.items()
                                if name == 'frozen' or name in (f'no_replay_s{step}', f'replay_s{step}')}
                    frontiers[str(step)] = evaluate_batches([{'scope': control_key + f':s{step}',
                        'data_key': digest(root / f'{role}-cases.jsonl') if role != 'old' else digest(source / 'train-cases.jsonl'),
                        'report': report, 'artifacts': selected,
                        'geometric': {name: geometry[name] for name in selected}}], partition=partition)
                summaries[key][role][str(wave)] = {'scores': report['scores'], 'answers': audit_cases(report, data['cases'], verify),
                    'geometry': geometry, 'pareto_by_stage': frontiers}
                print('Measured', key, role, wave, flush=True)
    stream_order = [r['scenario'] for role in cases if role.startswith('train-') for r in cases[role].values()]
    temporal = {key: temporal_summary(groups, stream_order, protocol['updates'], protocol['batch_size'])
                for key, groups in measured.items()}
    for stages in temporal.values():
        for step, cohorts in stages.items():
            expected_counts = {'old': 16, 'held_out': 32, 'seen': int(step) * protocol['batch_size'],
                'future': (protocol['updates'] - int(step)) * protocol['batch_size'],
                'next_batch': protocol['batch_size'] if int(step) < protocol['updates'] else 0}
            for cohort, methods in cohorts.items():
                if any(values['contexts'] != expected_counts[cohort] for values in methods.values()):
                    raise ValueError('incomplete temporal evaluation coverage')
    check(root, protocol); verify_bindings(bound)
    write(root / 'results.json', {'schema': 'alc-long-stream-results.v1', 'protocol_sha256': digest(root / 'protocol.json'),
        'summary': summaries, 'history': history, 'temporal': temporal, 'stream_scenario_order': stream_order,
        'seen_boundary': 'step * batch_size in stream_scenario_order; remaining suffix is not yet ingested',
        'reference_controls_exact': True, 'production_eligible': False})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__); commands = parser.add_subparsers(dest='command', required=True)
    registration = commands.add_parser('register')
    for name in ('measurements', 'learners', 'bin', 'output'): registration.add_argument(name, type=lambda s: Path(s).resolve())
    registration.add_argument('--updates', type=int, default=12); registration.add_argument('--batch-size', type=int, default=8)
    execution = commands.add_parser('run'); execution.add_argument('output', type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    if args.command == 'register': register(args)
    else: run(args.output)
