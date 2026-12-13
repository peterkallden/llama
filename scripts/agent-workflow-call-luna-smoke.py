#!/usr/bin/env python3
"""Isolated Luna diagnosis-to-debug workflow call/return smoke. Requires OPENAI_API_KEY."""
import argparse
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import urllib.request
import urllib.error
import uuid


def port():
    with socket.socket() as sock:
        sock.bind(('127.0.0.1', 0))
        return sock.getsockname()[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--probe-debug', action='store_true')
    parser.add_argument('--inspect-locals', action='store_true')
    parser.add_argument('--require-child', action='store_true', help='Make the diagnosis-to-debug call mandatory in the test package')
    parser.add_argument('--bounded-child', action='store_true', help='Use a deterministic status/close child to isolate engine composition from interactive debugger choices')
    parser.add_argument('--daemon', required=True)
    parser.add_argument('--web', required=True)
    parser.add_argument('--image', default='localhost/llama-agent-dev:lifecycle-debug')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    root = Path(tempfile.mkdtemp(prefix='agent-debug-web-'))
    print('Isolated test root:', root, flush=True)
    args.output.mkdir(parents=True, exist_ok=True)
    source = root / 'source'
    source.mkdir()
    (source / 'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.16)\nproject(Repair CXX)\nadd_executable(app main.cpp)\nenable_testing()\nadd_test(NAME addition COMMAND app)\n')
    (source / 'main.cpp').write_text('#include <cstdio>\nint main() {\n int left=2; int right=3;\n int result=left-right;\n printf("%d\\n",result);\n return result==5?0:1;\n}\n')
    subprocess.run(['git', 'init', '-q', str(source)], check=True)
    subprocess.run(['git', '-C', str(source), 'add', '.'], check=True)
    subprocess.run(['git', '-C', str(source), '-c', 'user.name=Fixture', '-c', 'user.email=fixture@example.invalid', 'commit', '-qm', 'Fixture'], check=True)
    ports = set()
    while len(ports) < 3:
        ports.add(port())
    daemon_port, web_port, mcp_port = sorted(ports)
    token = 'fixture-' + uuid.uuid4().hex
    tools = ['project.sources.list', 'repository.snapshot', 'development.build', 'diagnostics.failure_summary',
             'development.discover', 'repository.read', 'debug.start', 'debug.inspect', 'debug.breakpoints', 'debug.control', 'resource.read']
    config = {
        'model': {'backend': 'http', 'profile': 'fixture'},
        'bootstrap': {'package': str(Path(__file__).resolve().parents[1] / 'docs/examples/agent-bootstrap-workflows-v1.json')},
        'runtime': {'default_mode': 'agent', 'max_reflection_rounds': 4, 'max_plan_revisions': 3, 'agent_blueprint': 'bootstrap.default:development-failure-diagnosis-v1', 'agent_trace': True, 'memory_learn': 'off', 'context_size': 8192, 'n_predict': 4096},
        'stores': {name: {'backend': 'cozo', 'path': str(root / (name + '.db'))} for name in ('memory', 'plan', 'data')},
        'resources': {'blob_backend': 'fs', 'blob_root': str(root / 'blobs'), 'metadata_backend': 'cozo', 'metadata_db': str(root / 'resources.db')},
        'tools': {'profile': 'fixture', 'capabilities': {'fixture.tools': tools}, 'profiles': {'fixture': {
            'include_capabilities': ['fixture.tools'], 'allow_network': False, 'allow_policy_gated_writes': True,
            'operation_reviews': {'development.build': 'allow', 'debug.start': 'allow', 'debug.control': 'allow', 'debug.breakpoints': 'allow'}}}},
        'diagnostics': {'semantic_backend': 'text'},
        'sandbox': {'backend': 'docker', 'docker': {'executable': 'podman', 'default_image': args.image},
            'workspace': {'root': str(root / 'workspaces'), 'artifact_root': str(root / 'artifacts')},
            'classes': {'developer-build': {'image': args.image, 'timeout_ms': 180000, 'memory_bytes': 2147483648, 'cpu_count': 2,
                'process_count': 256, 'max_input_resource_bytes': 67108864, 'allow_artifacts': True, 'filesystem': 'workspace_write', 'network': 'none'}},
            'debug_adapters': {'native': {'program': '/usr/bin/lldb-dap-18', 'arguments': [], 'launch_options': {'initCommands': ['settings set target.disable-aslr false']}}},
            'development_targets': {'cmake-lifecycle': {'lifecycle_system': 'cmake', 'build_program': 'python3',
                'build_arguments': ['/opt/llama-agent/agent-development-lifecycle.py'], 'working_directory': '/workspace/source'}}},
        'mcp': {'inbound': {'enabled': True, 'listen': '127.0.0.1', 'port': mcp_port, 'agent_tools': True, 'tokens': [{
            'id': 'fixture', 'token_env': 'LLAMA_DEBUG_FIXTURE_TOKEN', 'namespace': 'web', 'project': 'fixture-default', 'audience': 'agent',
            'tool_profile': 'fixture', 'allow_writes': True, 'allow_project_selection': True}]}},
        'jsonl': {'tcp': {'enabled': True, 'listen': '127.0.0.1', 'port': daemon_port}, 'unix_socket': {'enabled': False}},
        'models': {'schema_version': 1, 'directory': str(root / 'models'), 'bases': {'fixture': {'kind': 'generation', 'backend': 'http',
            'endpoint': 'http://127.0.0.1:9', 'model_id': 'not-invoked', 'load': 'lazy'}},
            'profiles': {'fixture': {'base': 'fixture', 'context_size': 8192, 'load': 'lazy'}}, 'routing': {'default_profile': 'fixture'}}}
    local = json.loads((Path.home() / 'scripts/llama-agent-web-config.json').read_text())
    config['models']['bases']['fixture'] = local['models']['bases']['openai-luna']
    if args.require_child:
        package = json.loads(Path(config['bootstrap']['package']).read_text())
        diagnosis = next(item for item in package['workflows'] if item['workflow_ref'] == 'workflow://development/failure-diagnosis')
        diagnosis['continuation_links'][0]['optional'] = False
        required_package = root / 'required-child-package.json'
        required_package.write_text(json.dumps(package))
        config['bootstrap']['package'] = str(required_package)
    if args.bounded_child:
        package = json.loads(Path(config['bootstrap']['package']).read_text())
        child = next(item for item in package['workflows'] if item['workflow_ref'] == 'workflow://development/debug')
        child['transitions'] = [item for item in child['transitions'] if item['id'] in ('discover-debug', 'start-session', 'session-status', 'close-session')]
        next(item for item in child['transitions'] if item['id'] == 'discover-debug')['to'] = 'launch'
        next(item for item in child['transitions'] if item['id'] == 'session-status')['to'] = 'close'
        package_path = root / 'bounded-child-package.json'
        package_path.write_text(json.dumps(package))
        config['bootstrap']['package'] = str(package_path)
    config['model']['embedding_model'] = local['model']['embedding_model']
    config['models']['profiles']['fixture']['context_size'] = 32768
    config['models']['profiles']['fixture']['tool_output_format'] = 'native'
    (root / 'config.json').write_text(json.dumps(config))
    env = {**os.environ, 'LLAMA_DEBUG_FIXTURE_TOKEN': token, 'LLAMA_CACHE': str(root / 'cache')}
    if not env.get('OPENAI_API_KEY'):
        raise RuntimeError('OPENAI_API_KEY must be supplied through the local environment')
    processes, logs = [], []
    base = 'http://127.0.0.1:' + str(web_port)

    def start(name, command, listen):
        log = open(root / (name + '.log'), 'wb')
        logs.append(log)
        process = subprocess.Popen(command, env=env, stdout=log, stderr=subprocess.STDOUT)
        processes.append(process)
        for _ in range(600):
            try:
                with socket.create_connection(('127.0.0.1', listen), timeout=.1):
                    return
            except OSError:
                if process.poll() is not None:
                    raise RuntimeError(name + ' stopped; logs: ' + str(root))
                time.sleep(.05)
        raise RuntimeError(name + ' did not listen; logs: ' + str(root))

    def call(path, body=None, allow_failure=False):
        request = urllib.request.Request(base + path, headers={'Authorization': 'Bearer ' + token, 'Content-Type': 'application/json', 'Origin': base},
            data=None if body is None else json.dumps(body).encode())
        try:
            with urllib.request.urlopen(request, timeout=600) as response:
                return json.load(response)
        except urllib.error.HTTPError as error:
            value = json.loads(error.read())
            if not allow_failure:
                raise RuntimeError(str(error.code) + ': ' + json.dumps(value)) from error
            value['_http_status'] = error.code
            return value

    try:
        start('daemon', [args.daemon, '--config', str(root / 'config.json'), '--agent-trace', '--generation-trace'], daemon_port)
        start('web', [args.web, '--listen', '127.0.0.1', '--port', str(web_port), '--daemon-port', str(daemon_port),
            '--web-bearer-token-env', 'LLAMA_DEBUG_FIXTURE_TOKEN', '--daemon-authorization', 'Bearer ' + token], web_port)
        project = call('/api/v1/projects', {'name': 'Debug repair fixture'})['project']['id']
        endpoint = '/api/v1/projects/' + project + '/sources'
        proposed = call(endpoint, {'operation': 'propose', 'source': {'name': 'Reproduction', 'kind': 'git', 'root': str(source), 'writable': True}})
        call(endpoint, {'operation': 'approve', 'proposal_id': proposed['proposal_id'], 'expected_revision': proposed['revision'], 'confirmed': True})
        chat = call('/api/v1/chats', {'project_id': project, 'session_id': 'web-' + uuid.uuid4().hex, 'title': 'Debug fixture'})['chat']['id']
        evidence = []

        def native(name, arguments, selected_session):
            request_id = str(uuid.uuid4())
            command = {'command': 'execute_tool', 'authorization': 'Bearer ' + token, 'request_id': request_id,
                'namespace_id': 'web', 'project_id': project, 'session_id': selected_session,
                'tool_name': name, 'arguments': arguments, 'read_only_only': False}
            with socket.create_connection(('127.0.0.1', daemon_port), timeout=180) as connection:
                connection.settimeout(180)
                connection.sendall((json.dumps({'authorization': 'Bearer ' + token}) + '\n').encode())
                with connection.makefile('rb') as stream:
                    for _ in range(100):
                        authentication = json.loads(stream.readline(16 * 1024 * 1024))
                        if authentication.get('message_type') == 'response':
                            assert authentication.get('ok'), authentication
                            break
                    connection.sendall((json.dumps(command) + '\n').encode())
                    for _ in range(1000):
                        line = stream.readline(16 * 1024 * 1024)
                        if not line:
                            break
                        response = json.loads(line)
                        if response.get('message_type') == 'response' and response.get('request_id') == request_id:
                            return response
            raise RuntimeError('No authenticated daemon tool response')

        def tool(name, arguments, allow_failure=False, session=None):
            if name.startswith('debug.') or name == 'development.build':
                value = native(name, arguments, session or chat)
            else:
                value = call('/api/v1/tools/call', {'project_id': project, 'session_id': session or chat, 'tool_name': name, 'arguments': arguments}, allow_failure=allow_failure)
            evidence.append({'tool': name, 'response': value})
            (args.output / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')
            structured = value.get('tool', {}).get('structured_content', {})
            if not allow_failure:
                assert structured.get('ok'), value
            return structured.get('result', {})

        snapshot = tool('repository.snapshot', {})
        ref = snapshot.get('resource_uri') or snapshot.get('resource_ref') or snapshot.get('project_source', {}).get('source_snapshot_ref')
        assert ref, snapshot
        denied = call('/api/v1/tools/call', {'project_id': project, 'session_id': chat, 'tool_name': 'development.build',
            'arguments': {'target': 'cmake-lifecycle', 'unit': 'CMakeLists.txt', 'configuration': 'Debug', 'source_snapshot_ref': ref}}, allow_failure=True)
        assert not denied.get('ok') and denied.get('_http_status') == 422, denied
        evidence.append({'boundary': 'generic web tool calls remain read-only', 'denied': True})
        tool('development.build', {'target': 'cmake-lifecycle', 'unit': 'CMakeLists.txt', 'configuration': 'Debug', 'source_snapshot_ref': ref}, True)
        resources = call('/api/v1/resources?scope=project&project_id=' + project + '&limit=100')['resources']
        receipt = next(item['uri'] for item in resources if item.get('mime_type') == 'application/vnd.llama-agent.development-receipt+json')
        summary = tool('diagnostics.failure_summary', {'receipt_ref': receipt})
        assert summary['current']['status'] == 'failed' and summary['current']['reproduction']['arguments']['unit'] == 'CMakeLists.txt', summary
        retained_log = next(item for item in summary['current'].get('artifacts', []) if item['name'] == 'test.log')
        assert retained_log['uri'].startswith('agent-resource://') and retained_log['sha256'].startswith('sha256:'), retained_log
        original_log = tool('resource.read', {'uri': retained_log['uri'], 'max_bytes': 8192})
        if args.probe_debug:
            probe = tool('debug.start', {'receipt_ref': receipt, 'adapter': 'native', 'program': 'build/app'})
            (args.output / 'debug-start.json').write_text(json.dumps(probe, indent=2) + '\n')
            tool('debug.control', {'session_id': probe['session_id'], 'action': 'terminate'})
            return
        result = call('/api/v1/turns', {'project_id': project, 'session_id': chat,
            'turn_id': 'workflow-call-smoke', 'prompt':
            'Diagnose the retained failed test receipt ' + receipt + '. Use the declared diagnosis workflow and its debug call. '
            'The observed generated program is build/app and adapter native. ' +
            ('Set main.cpp line 4 as a breakpoint, inspect the stopped stack and local variables. ' if args.inspect_locals else
             'This is a workflow composition test: verify only the session status; no stack, variables, stepping or breakpoints are required. ') +
            'Terminate the debug session, return to the diagnosis workflow and summarize the retained test failure. Do not repair or rebuild the source.'}, allow_failure=True)
        (args.output / 'luna-result.json').write_text(json.dumps(result, indent=2) + '\n')
        print('Luna result saved:', args.output / 'luna-result.json', flush=True)
        trace = json.dumps(result.get('trace', []))
        if 'return terminal child workflow to saved caller' not in trace:
            raise AssertionError('No verified workflow return in Luna trace; inspect ' + str(root))
        if not result.get('ok'):
            raise AssertionError('Luna turn failed; inspect retained result and daemon log at ' + str(root))
    finally:
        (args.output / 'process-status.json').write_text(json.dumps({'root': str(root), 'returncodes_before_cleanup': [p.poll() for p in processes]}, indent=2))
        for process in reversed(processes):
            process.terminate()
            try:
                process.wait(timeout=15)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        for log in logs:
            log.close()


if __name__ == '__main__':
    main()
