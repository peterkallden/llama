#!/usr/bin/env python3
"""Host-profile driver for one source-bound configure/build/test operation.

Run only through the existing development execution policy. Project build files
are executable input. Commands are argument vectors; this is not a shell tool.
All stages share one disposable workspace. A nonzero stage stops the chain.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
from agent_development_evidence import capture


def commands(system, source, work, configuration, project=None, preset=None):
    if system == 'cmake':
        query = work / 'build/.cmake/api/v1/query'
        query.mkdir(parents=True, exist_ok=True)
        (query / 'codemodel-v2').touch()
        return [('configure', ['cmake'] + (['--preset', preset] if preset else []) + ['-S', str(source), '-B', str(work / 'build')] + (['-DCMAKE_BUILD_TYPE=' + configuration] if configuration else [])),
                ('build', ['cmake', '--build', str(work / 'build')] + (['--config', configuration] if configuration else [])),
                ('test', ['ctest', '--test-dir', str(work / 'build')] + (['-C', configuration] if configuration else []) + ['--output-on-failure', '--no-tests=error'])]
    if system == 'cargo':
        return [('configure', ['cargo', 'metadata', '--format-version', '1', '--no-deps', '--offline']),
                ('build', ['cargo', 'build', '--message-format=json', '--offline', '--target-dir', str(work / 'target')] + (['--release'] if configuration == 'Release' else ([] if configuration == 'Debug' else ['--profile', configuration]))),
                ('test', ['cargo', 'test', '--offline', '--target-dir', str(work / 'target')] + (['--release'] if configuration == 'Release' else ([] if configuration == 'Debug' else ['--profile', configuration])))]
    # Restore uses an empty local feed by default. Dependency acquisition needs
    # a separately approved profile; do not silently enable network access.
    feed = work / 'empty-feed'
    feed.mkdir(exist_ok=True)
    selection = [str(project)] if project else []
    return [('configure', ['dotnet', 'restore'] + selection + ['--source', str(feed)]),
            ('build', ['dotnet', 'build'] + selection + ['--no-restore', '--configuration', configuration, '-p:ErrorLog=' + str(work / 'compiler.sarif') + ',version=2.1']),
            ('test', ['dotnet', 'test'] + selection + ['--no-build', '--no-restore', '--configuration', configuration])]


def output_tail(path):
    with path.open('rb') as stream:
        stream.seek(max(0, path.stat().st_size - 2048))
        return stream.read(2048).decode('utf-8', errors='replace')


def compiler_evidence(system, log, work):
    """Keep bounded native compiler records alongside human-readable tails."""
    records = []
    if system == 'cargo':
        with log.open(errors='replace') as stream:
            for index, line in enumerate(stream):
                if index >= 8192 or len(line) > 65536:
                    break
                try:
                    item = json.loads(line)
                except ValueError:
                    continue
                if isinstance(item, dict) and item.get('reason') == 'compiler-message':
                    records.append(item)
    elif system == 'dotnet':
        path = work / 'compiler.sarif'
        if path.is_file() and path.stat().st_size <= 8192:
            return {'compiler_output': path.read_text(errors='replace'), 'diagnostics_complete': False}
    text = ''
    for record in records:
        line = json.dumps(record) + '\n'
        if len((text + line).encode()) > 8192:
            break
        text += line
    return {'compiler_output': text, 'diagnostics_complete': False}


def inventory(system, work, configure_output):
    result = {'targets': [], 'tests': [], 'complete': False}
    if system == 'cargo':
        metadata = json.loads(configure_output)
        for package in metadata.get('packages', []):
            for target in package.get('targets', []):
                result['targets'].append({'package': package['name'], 'name': target['name'], 'kinds': target['kind']})
        result['limitations'] = ['Cargo metadata targets do not enumerate individual tests.']
    elif system == 'cmake':
        reply = work / 'build/.cmake/api/v1/reply'
        indexes = sorted(reply.glob('index-*.json'))
        if indexes:
            index = json.loads(indexes[-1].read_text())
            model_ref = index.get('reply', {}).get('codemodel-v2', {}).get('jsonFile', '')
            if model_ref and Path(model_ref).name == model_ref:
                model = json.loads((reply / model_ref).read_text())
                for config in model.get('configurations', []):
                    for target in config.get('targets', []):
                        result['targets'].append({'name': target['name'], 'configuration': config['name']})
        result['limitations'] = ['CMake codemodel excludes some utility targets; test execution is reported separately.']
    else:
        result['limitations'] = ['.NET test enumeration requires a test adapter; a successful invocation alone is insufficient.']
    if len(json.dumps(result)) > 8192:
        result['targets'] = []
        result['limitations'] = ['Target inventory exceeded the 8 KiB report budget; inspect retained metadata.']
    return result


def run(args):
    if args.preset and args.system != 'cmake':
        raise ValueError('configure presets require CMake')
    if args.configuration is None and not args.preset:
        args.configuration = 'Debug'
    source = Path(args.source).resolve(strict=True)
    work = Path(args.work).resolve()
    if not source.is_dir() or work == source or source in work.parents or work in source.parents:
        raise ValueError('source and work must be separate, non-nested directories')
    if work.exists() and any(work.iterdir()):
        raise ValueError('work must be empty; prior generated state cannot be reused')
    work.mkdir(parents=True, exist_ok=True)
    # Retain the immutable host-staged source; tools may generate lock/obj files.
    staged = work / 'source'
    if any(p.is_symlink() for p in source.rglob('*')):
        raise ValueError('source symlinks are not supported')
    shutil.copytree(source, staged)
    report = {'schema': 'development-lifecycle.v1', 'build_system': args.system,
              'configuration': args.configuration, 'preset': args.preset, 'stages': [], 'status': 'failed',
              'limitations': ['Successful test invocation does not establish test count or coverage.']}
    unit = staged
    manifest = None
    if args.unit:
        manifest = (staged / args.unit).resolve(strict=True)
        if staged not in manifest.parents or not manifest.is_file():
            raise ValueError('unit must be a manifest within the source')
        unit = manifest.parent
    report['unit'] = manifest.relative_to(staged).as_posix() if manifest else '.'
    for phase, argv in commands(args.system, unit, work, args.configuration, manifest, args.preset):
        started = time.monotonic()
        log = work / (phase + '.log')
        try:
            with log.open('wb') as output:
                process = subprocess.Popen(argv, cwd=unit, stdout=output, stderr=subprocess.STDOUT,
                                           start_new_session=True)
                try:
                    code = process.wait(timeout=args.timeout)
                    status = 'passed' if code == 0 else 'failed'
                except subprocess.TimeoutExpired:
                    import signal
                    os.killpg(process.pid, signal.SIGKILL)
                    process.wait()
                    code, status = None, 'timed_out'
        except OSError as error:
            log.write_text(str(error))
            code, status = None, 'unavailable'
        report['stages'].append({'phase': phase, 'status': status, 'exit_code': code,
            'elapsed_ms': round((time.monotonic() - started) * 1000), 'command': argv,
            'output_tail': output_tail(log)})
        if phase == 'build':
            report['stages'][-1].update(compiler_evidence(args.system, log, work))
        if phase == 'configure' and status == 'passed':
            try:
                if log.stat().st_size > 16 * 1024 * 1024:
                    raise ValueError('Configure output exceeds metadata parsing budget')
                report['inventory'] = inventory(args.system, work, log.read_text(errors='replace'))
            except (ValueError, KeyError, OSError) as error:
                report['inventory'] = {'complete': False, 'error': str(error)}
        if status != 'passed':
            break
        if phase == 'build' and getattr(args, 'stop_after_build', False):
            report['status'] = 'passed'
            report['execution_mode'] = 'build_for_debug'
            break
    else:
        report['status'] = 'passed'
    artifact_dir = getattr(args, 'artifact_dir', None) or ('/workspace/artifacts' if Path('/workspace/artifacts').is_dir() else work / 'artifacts')
    try:
        report['evidence'] = capture(work, artifact_dir)
    except (OSError, ValueError) as error:
        report['evidence'] = {'complete': False, 'artifacts': [], 'crash_bundles': [], 'limitations': ['Evidence capture failed: ' + str(error)]}
    (work / 'result.json').write_text(json.dumps(report, indent=2))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--system', choices=['cmake', 'cargo', 'dotnet'], required=True)
    parser.add_argument('--source', required=True)
    parser.add_argument('--preset', help='Project-defined CMake configure preset')
    parser.add_argument('--unit', help='Source-relative project manifest')
    parser.add_argument('--work', required=True)
    parser.add_argument('--configuration')
    parser.add_argument('--timeout', type=int, default=120)
    args = parser.parse_args()
    if not 1 <= args.timeout <= 1200:
        parser.error('timeout must be between 1 and 1200 seconds per stage')
    try:
        report = run(args)
    except (ValueError, OSError) as error:
        report = {'schema': 'development-lifecycle.v1', 'status': 'failed', 'stages': [], 'error': str(error)}
    print(json.dumps(report))
    return 0 if report['status'] == 'passed' else 1


if __name__ == '__main__':
    sys.exit(main())
