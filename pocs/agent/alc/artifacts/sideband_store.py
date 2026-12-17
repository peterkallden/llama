"""Versioned sideband artifacts using the existing JSON/NPZ research storage.

One atomic STATE file publishes a complete immutable version and its pending
queue. A short directory lock serializes publishers/readers; pinned requests
retain their own arrays. No original-model file is writable through this API.
"""
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import uuid
from .provenance import digest


def atomic_json(path, value):
    temporary = path.with_name(path.name+'.'+uuid.uuid4().hex+'.tmp')
    try:
        with temporary.open('x') as stream:
            json.dump(value,stream,indent=2,allow_nan=False); stream.write('\n'); stream.flush(); os.fsync(stream.fileno())
        os.replace(temporary,path)
    finally:
        temporary.unlink(missing_ok=True)


class VersionStore:
    def __init__(self, root):self.root = Path(root)

    @contextmanager
    def locked(self):
        lock = self.root/'.writer-lock'
        try:lock.mkdir()
        except FileExistsError:raise RuntimeError('sideband store is busy; a stopped writer may require lock recovery') from None
        try:yield
        finally:lock.rmdir()

    def state(self):
        state = json.loads((self.root/'STATE.json').read_text())
        if digest(self.root/'config.json') != state['config_sha256']:raise ValueError('sideband configuration changed')
        if state['current'] not in state['versions'] or state['current_sha256'] != state['versions'][state['current']]:raise ValueError('active version binding changed')
        return state

    def config(self):return json.loads((self.root/'config.json').read_text())

    def version(self, name, expected_sha=None):
        if not re.fullmatch(r'v[0-9]{8}',name):raise ValueError('invalid sideband version')
        folder = self.root/'versions'/name
        if expected_sha is not None and digest(folder/'manifest.json') != expected_sha:raise ValueError('version manifest changed')
        manifest = json.loads((folder/'manifest.json').read_text())
        if manifest['version'] != name or manifest['config_sha256'] != digest(self.root/'config.json'):raise ValueError('version binding mismatch')
        if digest(folder/'replay.json') != manifest['replay_sha256']:raise ValueError('version replay changed')
        return folder, manifest, json.loads((folder/'replay.json').read_text())

    def save_state(self, state):atomic_json(self.root/'STATE.json',state)

    def save_and_collect(self, state):
        keep = {state['current']}
        for name in reversed(list(state['versions'])):
            if len(keep) >= self.config()['max_versions']:break
            keep.add(name)
        removed = [name for name in state['versions'] if name not in keep]
        state['versions'] = {name:sha for name,sha in state['versions'].items() if name in keep}
        state['published'] = [name for name in state['published'] if name in keep]
        self.save_state(state)
        for name in removed:shutil.rmtree(self.root/'versions'/name)
