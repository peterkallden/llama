"""Operator-selected offline sources for one shared ALC; namespaces are provenance."""
import ctypes
from contextlib import closing
import hashlib
import json
import math
import re
import shutil
import tempfile
from pathlib import Path
import sqlite3
from artifacts.provenance import digest


def read_bytes(path, limit):
    path = Path(path)
    if path.is_symlink() or not path.is_file():
        raise ValueError(f'not a regular source file: {path}')
    with path.open('rb') as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise ValueError(f'source byte limit exceeded: {path}')
    return data


def json_object(data):
    def pairs(items):
        result = {}
        for key, value in items:
            if key in result: raise ValueError('duplicate JSON key')
            result[key] = value
        return result
    def number(text):
        value = float(text)
        if not math.isfinite(value): raise ValueError('nonfinite JSON value')
        return value
    value = json.loads(data, object_pairs_hook=pairs, parse_float=number,
        parse_constant=lambda value: (_ for _ in ()).throw(ValueError('nonfinite JSON value')))
    if not isinstance(value, dict): raise ValueError('source record must be an object')
    return value


def producer_identity(data):
    """Existing C++ corpus-builder identity, distinct from integrity SHA-256."""
    value = 1469598103934665603
    for byte in data:
        value = ((value ^ byte) * 1099511628211) & ((1 << 64) - 1)
    return f'identity:fnv1a64:{value:016x}'


def offline_bundle(root, max_bytes=64 * 1024 * 1024, max_rows=10000):
    root = Path(root).resolve()
    payload = read_bytes(root / 'corpus.jsonl', max_bytes)
    manifest_bytes = read_bytes(root / 'corpus-manifest.json', 1024 * 1024)
    manifest = json_object(manifest_bytes)
    if type(manifest.get('schema_version')) is not int or manifest.get('schema_version') != 1 or manifest.get('jsonl_hash') != producer_identity(payload):
        raise ValueError('offline corpus producer identity mismatch')
    objective = manifest.get('objective')
    if objective not in ('sft', 'dpo'): raise ValueError('unsupported corpus objective')
    rows = [json_object(line) for line in payload.splitlines() if line.strip()]
    if len(rows) > max_rows: raise ValueError('offline corpus row limit exceeded')
    ids = [row.get('candidate_id') for row in rows]
    if not all(isinstance(value, str) and value for value in ids) or len(set(ids)) != len(ids) or ids != manifest.get('candidate_ids'):
        raise ValueError('offline candidate coverage mismatch')
    split_counts = {}
    for row in rows:
        split_counts[row.get('split')] = split_counts.get(row.get('split'), 0) + 1
    if split_counts != manifest.get('split_counts'): raise ValueError('offline split counts mismatch')
    if set(manifest.get('held_out_candidate_ids', [])) & set(ids):
        raise ValueError('held-out exclusion present in corpus')
    if {r['candidate_id'] for r in rows if r.get('replay')} != set(manifest.get('replay_candidate_ids', [])):
        raise ValueError('offline replay coverage mismatch')
    bindings = {str(root / 'corpus.jsonl'): hashlib.sha256(payload).hexdigest(),
                str(root / 'corpus-manifest.json'): hashlib.sha256(manifest_bytes).hexdigest()}
    if (root / 'job.json').exists():
        job_bytes = read_bytes(root / 'job.json', 65536)
        job = json_object(job_bytes)
        bundle = producer_identity(manifest_bytes + b'\n' + payload)
        if job.get('corpus_bundle_hash') != bundle or job.get('corpus_revision_id') != 'learning://corpus/' + bundle or job.get('objective') != objective:
            raise ValueError('offline job/corpus binding mismatch')
        bindings[str(root / 'job.json')] = hashlib.sha256(job_bytes).hexdigest()
    return manifest, rows, bindings


def sqlite_snapshot(source, destination, max_bytes=64 * 1024 * 1024):
    """Recover a hot rollback journal only in an owned stable copy."""
    source=Path(source).resolve();destination=Path(destination)
    if destination.exists():raise ValueError('snapshot already exists')
    if source.is_symlink() or not source.is_file() or source.stat().st_size>max_bytes:
        raise ValueError('invalid or oversized SQLite source')
    try:
        with closing(sqlite3.connect(source.as_uri()+'?mode=ro',uri=True)) as original:
            with closing(sqlite3.connect(destination)) as copy:original.backup(copy)
    except sqlite3.OperationalError as error:
        destination.unlink(missing_ok=True)
        journal=Path(str(source)+'-journal')
        if 'readonly' not in str(error).replace(' ','').lower() or not journal.is_file() or Path(str(source)+'-wal').exists():raise
        inputs=[source,journal]
        if sum(p.stat().st_size for p in inputs)>max_bytes:raise ValueError('recovery input byte limit exceeded') from error
        hashes={str(p):digest(p) for p in inputs}
        with tempfile.TemporaryDirectory(prefix='alc-recover-',dir=destination.parent) as folder:
            owned=Path(folder)/'database.sqlite'
            shutil.copyfile(source,owned);shutil.copyfile(journal,str(owned)+'-journal')
            if any(digest(Path(path))!=sha for path,sha in hashes.items()):raise ValueError('SQLite source changed during owned recovery')
            with closing(sqlite3.connect(owned)) as recovered:
                recovered.execute('SELECT count(*) FROM sqlite_master').fetchone()
                with closing(sqlite3.connect(destination)) as copy:recovered.backup(copy)
        if any(digest(Path(path))!=sha for path,sha in hashes.items()):raise ValueError('SQLite source changed during recovery')
    if destination.stat().st_size>max_bytes:
        destination.unlink();raise ValueError('snapshot byte limit exceeded')


class CozoSnapshot:
    """SQLite online backup from a read-only source; query only the owned copy."""
    def __init__(self, source, destination, library, max_bytes=64 * 1024 * 1024):
        self.source = Path(source).resolve(); self.destination = Path(destination).resolve()
        if not self.source.is_file() or self.source.stat().st_size > max_bytes:
            raise ValueError('Cozo source is missing or exceeds snapshot byte limit')
        if self.destination.exists(): raise ValueError('snapshot already exists')
        sqlite_snapshot(self.source,self.destination,max_bytes)
        self.snapshot_sha256 = digest(self.destination)
        self.library = ctypes.CDLL(str(Path(library).resolve()))
        self.library.cozo_open_db.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.POINTER(ctypes.c_int32)]
        self.library.cozo_open_db.restype = ctypes.c_void_p
        self.library.cozo_run_query.argtypes = [ctypes.c_int32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_bool]
        self.library.cozo_run_query.restype = ctypes.c_void_p
        self.library.cozo_free_str.argtypes = [ctypes.c_void_p]
        self.library.cozo_close_db.argtypes = [ctypes.c_int32]
        self.handle = ctypes.c_int32()
        error = self.library.cozo_open_db(b'sqlite', str(self.destination).encode(), b'{}', ctypes.byref(self.handle))
        if error: raise ValueError(self._string(error))

    def _string(self, pointer):
        if not pointer: raise ValueError('Cozo returned no response')
        try: return ctypes.string_at(pointer).decode('utf-8')
        finally: self.library.cozo_free_str(pointer)

    def _query(self, script):
        value = json_object(self._string(self.library.cozo_run_query(self.handle, script.encode(), b'{}', True)))
        if value.get('ok') is not True: raise ValueError('read-only Cozo query failed: ' + str(value.get('message', value.get('display', 'unknown'))))
        return value

    def relation_names(self):
        return [row[0] for row in self._query('::relations')['rows']]

    def relation_rows(self, name, limit):
        if not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*',name) or type(limit) is not int or not 1<=limit<=10000:
            raise ValueError('invalid relation name or row limit')
        columns=[row[0] for row in self._query('::columns '+name)['rows']]
        if not columns or any(not re.fullmatch(r'[A-Za-z_][A-Za-z0-9_]*',c) for c in columns):raise ValueError('unsupported relation columns')
        fields=','.join(columns)
        return self._query(f'?[{fields}] := *{name}{{{fields}}} :limit {limit+1}')

    def resources(self, max_rows):
        relations = self._query('::relations')
        if 'agent_resource' not in {row[0] for row in relations['rows']}:
            raise ValueError('snapshot is not an agent resource catalogue')
        columns = 'uri, name, purpose, scope, namespace_id, session_id, project_id, turn_id, sha256, expires_at, source_provider, source_tool'
        value = self._query(f'?[{columns}] := *agent_resource{{{columns}}} :limit {max_rows + 1}')
        if len(value['rows']) > max_rows: raise ValueError('resource catalogue row limit exceeded')
        return [dict(zip(value['headers'], row)) for row in value['rows']]

    def close(self):
        self.library.cozo_close_db(self.handle)


class ResourceReader:
    def __init__(self, descriptors, blob_root, max_bytes=4 * 1024 * 1024, now=0, max_total_bytes=64 * 1024 * 1024):
        self.index = {}; self.root = Path(blob_root).resolve(); self.max_bytes = max_bytes; self.now = now
        self.bindings = {}; self.bytes = 0; self.max_total_bytes = max_total_bytes
        for row in descriptors:
            if row['uri'] in self.index: raise ValueError('duplicate resource URI')
            self.index[row['uri']] = row

    def read(self, uri):
        row = self.index.get(uri)
        if row is None: raise ValueError('missing_resource')
        if row.get('scope') not in ('turn', 'session', 'project'): raise ValueError('invalid_resource_scope')
        if row.get('expires_at', 0) and row['expires_at'] <= self.now: raise ValueError('expired_resource')
        checksum = row['sha256'].removeprefix('sha256:')
        if len(checksum) != 64 or any(c not in '0123456789abcdef' for c in checksum): raise ValueError('invalid_blob_identity')
        path = self.root / 'blobs' / 'sha256' / checksum[:2] / checksum[2:4] / checksum
        if not path.resolve().is_relative_to(self.root): raise ValueError('blob_outside_root')
        if self.bytes >= self.max_total_bytes: raise RuntimeError('resource payload byte budget exceeded')
        data = read_bytes(path, self.max_bytes)
        if self.bytes + len(data) > self.max_total_bytes: raise RuntimeError('resource payload byte budget exceeded')
        if hashlib.sha256(data).hexdigest() != checksum: raise ValueError('blob_integrity_mismatch')
        self.bindings[str(path)] = checksum; self.bytes += len(data)
        return json_object(data)
