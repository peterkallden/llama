#!/usr/bin/env python3
"""Run isolated planned-work assignments through the existing authenticated MCP smoke."""
import argparse
import json
import os
from pathlib import Path
import secrets
import socket
import subprocess
import sys
import time


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--model-config', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--case', choices=('all', 'development', 'data'), default='all')
    args = parser.parse_args()
    root = args.output.resolve()
    root.mkdir(mode=0o700)
    if args.case == 'all':
        # Project-scoped workspace read receipts are intentionally reusable in
        # production. Independent experiments must not share their resource store.
        reports = []
        for name in ('development', 'data'):
            output = root / name
            with (root / (name + '.log')).open('w') as stream:
                completed = subprocess.run([sys.executable, str(Path(__file__).resolve()),
                    '--build', str(args.build.resolve()), '--model-config', str(args.model_config.resolve()),
                    '--output', str(output), '--case', name], stdout=stream, stderr=stream)
            result = output / 'result.json'
            if result.exists():
                reports.extend(json.loads(result.read_text()))
            else:
                reports.append({'case': name, 'passed': False, 'error': 'Case did not produce a result; inspect its log',
                                'exit_code': completed.returncode})
        (root / 'result.json').write_text(json.dumps(reports, indent=2))
        print(json.dumps(reports))
        return 0 if all(report['passed'] for report in reports) else 1
    repository = Path(__file__).resolve().parents[1]
    package = json.loads((repository / 'docs/examples/agent-bootstrap-workflows-v1.json').read_text())
    template = next(item for item in package['blueprints'] if item['id'] == 'planned-work-v1')
    generic_objectives = {phase['objective'][:256] for phase in template['steps']}
    fixture = root / 'source'
    fixture.mkdir()
    (fixture / 'sum.cpp').write_text('int sum(int left, int right) { return left - right; }\n')
    (fixture / 'requirements.md').write_text('The sum function must return 5 for inputs 2 and 3. This assignment is diagnostic: do not modify files.\n')
    (fixture / 'counts.csv').write_text('category,count\na,3\nb,5\nc,7\n')
    subprocess.run(['git', 'init', '-q', str(fixture)], check=True)
    source = json.loads(args.model_config.read_text())
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        port = sock.getsockname()[1]
    tools = ['repository.list', 'repository.read', 'repository.search', 'code.inspect', 'code.symbols', 'math.calculate', 'resource.read']
    tokens = {name: secrets.token_hex(32) for name in ('development', 'data')}
    config = {
        'schema_version': 1, 'model': source['model'], 'models': source['models'],
        'bootstrap': {'package': str(repository / 'docs/examples/agent-bootstrap-workflows-v1.json')},
        'runtime': {'context_size': 32768, 'n_predict': 4096, 'n_threads': 8, 'n_gpu_layers': 99,
                    'memory_learn': 'off', 'agent_trace': True, 'generation_trace': True,
                    'max_reflection_rounds': 8, 'max_plan_revisions': 6},
        'stores': {name: {'backend': 'cozo', 'path': str(root / (name + '.cozo'))} for name in ('memory', 'plan', 'data')},
        'resources': {'blob_backend': 'fs', 'blob_root': str(root / 'resources'),
                      'metadata_backend': 'cozo', 'metadata_db': str(root / 'resources.cozo')},
        'tools': {'repository_root': str(fixture), 'repository_namespace': 'local', 'repository_project': 'planned',
                  'profile': 'fixture', 'capabilities': {'fixture.tools': tools},
                  'profiles': {'fixture': {'include_capabilities': ['fixture.tools'], 'allow_network': False,
                                           'allow_policy_gated_writes': False}}},
        'diagnostics': {'semantic_backend': 'text'},
        'mcp': {'inbound': {'enabled': True, 'listen': '127.0.0.1', 'port': port, 'agent_tools': True,
                           'tokens': [{'id': name, 'token_env': 'LLAMA_PLANNED_' + name.upper() + '_TOKEN', 'audience': 'llama-agent',
                                       'namespace': 'local', 'project': 'planned', 'tool_profile': 'fixture', 'allow_writes': False}
                                      for name in tokens]}},
        'limits': {'worker_count': 1, 'inference_max_active': 1, 'max_tool_rounds': 16,
                   'max_continuations': 8, 'max_turn_seconds': 240, 'turn_timeout_ms': 240000},
        'jsonl': {'unix_socket': {'enabled': True, 'path': str(root / 'agent.sock'), 'mode': 384}},
    }
    path = root / 'config.json'
    path.write_text(json.dumps(config, indent=2))
    path.chmod(0o600)
    environment = {**os.environ, **{'LLAMA_PLANNED_' + name.upper() + '_TOKEN': token for name, token in tokens.items()}}
    log = (root / 'daemon.log').open('w')
    daemon = subprocess.Popen([str(args.build.resolve() / 'bin/llama-agent-daemon'), '--config', str(path),
                               '--agent-trace', '--generation-trace'], env=environment, stdin=subprocess.DEVNULL, stdout=log, stderr=log)
    reports = []
    try:
        for _ in range(120):
            if daemon.poll() is not None:
                raise RuntimeError('Fixture daemon stopped; inspect daemon.log')
            try:
                with socket.create_connection(('127.0.0.1', port), 1):
                    break
            except OSError:
                time.sleep(1)
        else:
            raise TimeoutError('Fixture daemon did not become ready')
        cases = [
            ('development', 'Use planned-work-v1 to diagnose sum.cpp against requirements.md. Establish concrete saved work phases before completing the investigation. Use a registered code overview workflow if applicable, then return to the main work plan. Explain the minimal corrected expression and verify the required example with math.calculate. Do not edit files. Report the expected result 5.', '5'),
            ('data', 'Use planned-work-v1 to analyze counts.csv. Establish concrete saved work phases, read the actual rows, verify the total with math.calculate, then review the complete result. Reuse inspected evidence and do not edit files. Report the total 15.', '15'),
        ]
        for name, task, expected in cases:
            if args.case != name:
                continue
            output = root / name
            command = ['python3', str(repository / 'scripts/agent-codex-runtime-smoke.py'),
                       '--url', 'http://127.0.0.1:' + str(port) + '/mcp', '--output', str(output), '--delegate',
                       '--blueprint-ref', 'bootstrap.default:planned-work-v1', '--task', task,
                       '--expected-response', expected, '--expected-workflow', '']
            with (root / (name + '.log')).open('w') as stream:
                completed = subprocess.run(command, env={**environment, 'LLAMA_AGENT_CODEX_MCP_TOKEN': tokens[name]},
                                           stdout=stream, stderr=stream, timeout=360)
            report = {'case': name, 'passed': completed.returncode == 0}
            if not report['passed']:
                protocol = output / 'protocol.jsonl'
                if protocol.exists():
                    last = json.loads(protocol.read_text().splitlines()[-1])
                    report['error'] = last.get('response', {}).get('result', {}).get('errorInfo', {}).get('safeSummary', 'Inspect case log')
            assignment = output / 'assignment.json'
            if assignment.exists():
                payload = json.loads(assignment.read_text())
                work = payload.get('plan', {}).get('work_plan', {})
                report.update({'plan_id': payload.get('plan_id'), 'work_plan': work,
                               'response': payload.get('response'), 'tools_used': payload.get('turn_summary', {}).get('tools_used', [])})
                phases = work.get('phases', [])
                report['concrete_phases'] = any(phase.get('objective') and phase['objective'] not in generic_objectives for phase in phases)
                report['phases_closed'] = bool(phases) and not work.get('truncated', True) and all(phase.get('status') in ('satisfied', 'not_needed') for phase in phases)
                report['verified_source'] = {'repository.read', 'math.calculate'}.issubset(report['tools_used'])
                report['returned_to_parent'] = work.get('workflow_call_depth', -1) == 0
                report['passed'] = report['passed'] and report['concrete_phases'] and report['phases_closed'] and report['verified_source'] and report['returned_to_parent']
            reports.append(report)
    finally:
        daemon.terminate()
        try:
            daemon.wait(timeout=15)
        except subprocess.TimeoutExpired:
            daemon.kill()
            daemon.wait()
        log.close()
        (root / 'result.json').write_text(json.dumps(reports, indent=2))
    print(json.dumps(reports))
    if not all(report['passed'] for report in reports):
        raise SystemExit(1)


if __name__ == '__main__':
    raise SystemExit(main())
