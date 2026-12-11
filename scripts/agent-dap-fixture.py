#!/usr/bin/env python3
"""Deterministic DAP peer; also accepts the Docker argv used by session tests."""
import json
import sys

if len(sys.argv) > 1 and sys.argv[1] == 'rm':
    sys.exit(0)

if 'quiet' in sys.argv:
    sys.stdin.buffer.read(1)
    sys.exit(0)
if 'closed' in sys.argv:
    sys.exit(0)
if 'malformed' in sys.argv:
    sys.stdout.buffer.write(b'Content-Length: invalid\r\n\r\n')
    sys.stdout.buffer.flush()
    sys.exit(0)


def send(message):
    body = json.dumps(message).encode()
    sys.stdout.buffer.write(b'Content-Length: ' + str(len(body)).encode() + b'\r\n\r\n' + body)
    sys.stdout.buffer.flush()


launch = None
while True:
    header = {}
    while True:
        line = sys.stdin.buffer.readline()
        if not line:
            sys.exit(0)
        if line == b'\r\n':
            break
        key, value = line.decode().split(':', 1)
        header[key] = value.strip()
    request = json.loads(sys.stdin.buffer.read(int(header['Content-Length'])))
    command = request['command']
    body = {}
    if command == 'initialize':
        body = {'supportsConfigurationDoneRequest': True}
    elif command == 'launch':
        launch = request
        send({'seq': 2, 'type': 'event', 'event': 'initialized'})
        continue
    elif command == 'threads':
        body = {'threads': [{'id': 11, 'name': 'main'}]}
    elif command == 'stackTrace':
        body = {'stackFrames': [{'id': 22, 'name': 'main', 'line': 4}]}
    elif command == 'scopes':
        body = {'scopes': [{'name': 'Locals', 'variablesReference': 33}]}
    elif command == 'variables':
        body = {'variables': [{'name': 'left', 'value': '2', 'variablesReference': 0}]}
    elif command == 'setBreakpoints':
        body = {'breakpoints': [{'verified': True, 'line': 4}]}
    send({'seq': 3, 'type': 'response', 'request_seq': request['seq'], 'command': command, 'success': True, 'body': body})
    if command == 'configurationDone':
        send({'seq': 4, 'type': 'response', 'request_seq': launch['seq'], 'command': 'launch', 'success': True})
        send({'seq': 5, 'type': 'event', 'event': 'stopped', 'body': {'reason': 'entry', 'threadId': 11}})
    if command in ('next', 'stepIn', 'stepOut', 'continue'):
        send({'seq': 6, 'type': 'event', 'event': 'continued', 'body': {'threadId': 11}})
        send({'seq': 7, 'type': 'event', 'event': 'stopped', 'body': {'reason': 'step', 'threadId': 11}})
    if command == 'disconnect':
        sys.exit(0)
