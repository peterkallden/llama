"""One collection tick, driven by the existing adaptation worker watch loop."""
from contextlib import contextmanager
import os
from pathlib import Path
import re
import shutil
import time
import uuid
from typing import TypedDict
from artifacts.learning_material import canonical, key
from artifacts.material_refresh import load_import
from artifacts.provenance import digest
from artifacts.sideband_store import atomic_json
from runtime.material_sources import json_object, read_bytes

DEFAULTS = {'max_rows': 10000, 'max_bytes': 64 * 1024 * 1024,
            'max_snapshots': 64, 'max_storage_bytes': 512 * 1024 * 1024,
            'retry_seconds': 300}


class CatalogueSource(TypedDict):
    catalogue: str
    blobs: str


class CollectionConfig(TypedDict):
    schema: str
    output_root: str
    bundles: list[str]
    catalogues: list[CatalogueSource]
    cozo_library: str | None
    max_rows: int
    max_bytes: int
    max_snapshots: int
    max_storage_bytes: int
    retry_seconds: int


def configuration(path) -> CollectionConfig:
    path = Path(path).resolve()
    value = json_object(read_bytes(path, 65536))
    allowed = {'schema', 'output_root', 'catalogues', 'bundles', 'cozo_library', *DEFAULTS}
    if value.get('schema') != 'alc-material-collection-config.v1' or set(value) - allowed:
        raise ValueError('unsupported collection configuration')
    def location(text):
        if not isinstance(text, str) or not text:
            raise ValueError('explicit collection path required')
        return str((path.parent / text).resolve())
    raw_bundles = value.get('bundles', [])
    raw_catalogues = value.get('catalogues', [])
    if not isinstance(raw_bundles, list) or not isinstance(raw_catalogues, list):
        raise ValueError('collection sources must be lists')
    bundles = [location(p) for p in raw_bundles]
    catalogues: list[CatalogueSource] = []
    for source in raw_catalogues:
        if not isinstance(source, dict) or set(source) != {'catalogue', 'blobs'}:
            raise ValueError('catalogue and blob root required')
        catalogues.append({'catalogue': location(source['catalogue']), 'blobs': location(source['blobs'])})
    if not catalogues and not bundles:
        raise ValueError('at least one collection source required')
    library = location(value.get('cozo_library')) if catalogues or value.get('cozo_library') else None
    output = Path(location(value.get('output_root')))
    sources = [Path(p) for p in bundles]
    if library is not None: sources.append(Path(library))
    sources.extend(Path(source[name]) for source in catalogues for name in ('catalogue', 'blobs'))
    if any(output == source or output in source.parents or source in output.parents for source in sources):
        raise ValueError('collection output and source roots must be separate')
    limits: dict[str, int] = {}
    for name, default in DEFAULTS.items():
        limit = value.get(name, default)
        if type(limit) is not int or limit < 1:
            raise ValueError('collection limits must be positive integers')
        limits[name] = limit
    if limits['max_snapshots'] > 256 or len(bundles) + len(catalogues) > 64:
        raise ValueError('collection source/history count exceeds bounds')
    return {'schema': value['schema'], 'output_root': str(output), 'bundles': bundles, 'catalogues': catalogues,
            'cozo_library': library, 'max_rows': limits['max_rows'], 'max_bytes': limits['max_bytes'],
            'max_snapshots': limits['max_snapshots'], 'max_storage_bytes': limits['max_storage_bytes'],
            'retry_seconds': limits['retry_seconds']}


@contextmanager
def collection_lock(root):
    """OS-owned lock is released on process death; immutable imports need no repair."""
    with (root / '.collection.lock').open('a+b') as handle:
        if os.name == 'nt':
            import msvcrt
            if handle.tell() == 0:
                handle.write(b'0'); handle.flush()
            handle.seek(0)
            try:
                msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
            except OSError:
                raise RuntimeError('collection is already running') from None
            try:
                yield
            finally:
                handle.seek(0); msvcrt.locking(handle.fileno(), msvcrt.LK_UNLCK, 1)
        else:
            import fcntl
            try:
                fcntl.flock(handle, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError:
                raise RuntimeError('collection is already running') from None
            try:
                yield
            finally:
                fcntl.flock(handle, fcntl.LOCK_UN)


def fingerprint(config: CollectionConfig):
    """Change hint only. Actual material always comes from a consistent import."""
    files = []
    for source in config['catalogues']:
        database = Path(source['catalogue'])
        files.append(database)
        files.extend(p for suffix in ('-wal', '-journal') if (p := Path(str(database) + suffix)).exists())
    for bundle in config['bundles']:
        files.extend(Path(bundle) / name for name in ('corpus.jsonl', 'corpus-manifest.json'))
        job = Path(bundle) / 'job.json'
        if job.exists(): files.append(job)
    library = config['cozo_library']
    if library is not None: files.append(Path(library))
    bound = {}
    for path in files:
        if not path.is_file() or path.is_symlink() or path.stat().st_size > config['max_bytes']:
            raise ValueError('missing or oversized collection source: ' + str(path))
        bound[str(path)] = digest(path)
    return key(bound)


def current_import(root):
    root = Path(root).resolve()
    state = json_object(read_bytes(root / 'STATE.json', 65536))
    name = state.get('current', '')
    if state.get('schema') != 'alc-material-collection-state.v1' or not re.fullmatch(r'v[0-9]{8}', name):
        raise ValueError('invalid current collection version')
    versions = state.get('versions', [])
    if (not versions or len(versions) > 256 or len(set(versions)) != len(versions) or versions[-1] != name or
            any(not isinstance(v, str) or not re.fullmatch(r'v[0-9]{8}', v) for v in versions)):
        raise ValueError('invalid collection history')
    folder = root / name
    if folder.is_symlink() or digest(folder / 'manifest.json') != state.get('manifest_sha256'):
        raise ValueError('current collection manifest changed')
    return folder, state


def semantic_identity(rows):
    values = [{k: v for k, v in row.items() if k not in ('id', 'source_id', 'source_observations')} for row in rows]
    return key(sorted(values, key=canonical))


def storage_bytes(root):
    total = 0
    for path in root.rglob('*'):
        if path.is_symlink(): raise ValueError('collection storage contains a symlink')
        if path.is_file(): total += path.stat().st_size
    return total


def recover_publication(root, config_sha, state):
    intent = root / 'PREPARE.json'
    committed = set(state['versions']) if state else set()
    if intent.exists():
        pending = json_object(read_bytes(intent, 65536))
        name = pending.get('version', '')
        if pending.get('config_sha256') != config_sha or not re.fullmatch(r'v[0-9]{8}', name):
            raise ValueError('invalid pending collection publication')
        version = root / name
        if version.exists() and (version.is_symlink() or digest(version / 'manifest.json') != pending.get('manifest_sha256')):
            raise ValueError('pending collection manifest changed')
        if name not in committed:
            parent = digest(root / 'STATE.json') if state else None
            if parent != pending.get('parent_state_sha256'):
                raise ValueError('pending collection parent changed')
            if version.exists(): shutil.rmtree(version)
        intent.unlink()
    for version in root.glob('v????????'):
        if re.fullmatch(r'v[0-9]{8}', version.name) and version.name not in committed:
            # Missing STATE is not permission to erase published evidence.
            raise ValueError('unaccounted collection version; explicit recovery required')


def collect(config_path, *, now=None):
    from import_learning_data import run
    config = configuration(config_path)
    root = Path(config['output_root']); root.mkdir(parents=True, exist_ok=True)
    config_sha = key(config)
    now = time.time() if now is None else now
    with collection_lock(root):
        previous = None; state = None
        if (root / 'STATE.json').exists():
            previous, state = current_import(root)
            if state['config_sha256'] != config_sha:
                raise ValueError('collection configuration changed; migrate explicitly or select a new output root')
            load_import(previous, config['max_rows'], config['max_bytes'])
        # Only unpublished staging directories are disposable. Published history
        # is retained because previous-import receipts bind immutable evidence.
        for orphan in root.glob('.scan-*'):
            if orphan.is_symlink(): raise ValueError('symlink in collection staging')
            if orphan.is_dir(): shutil.rmtree(orphan)
        recover_publication(root, config_sha, state)
        hint = fingerprint(config)
        if state and hint == state['input_fingerprint'] and 0 <= now - state['checked_at'] < config['retry_seconds']:
            return {'scanned': False, 'published': False, 'current': str(previous), 'reason': 'unchanged'}
        stage = root / ('.scan-' + uuid.uuid4().hex)
        try:
            inventory = run(stage, bundles=config['bundles'],
                catalogues=[(s['catalogue'], s['blobs']) for s in config['catalogues']],
                library=config.get('cozo_library'), max_rows=config['max_rows'], max_bytes=config['max_bytes'],
                previous=[previous] if previous else [])
            rows, receipt = load_import(stage, config['max_rows'], config['max_bytes'])
            semantic = semantic_identity(rows)
            if state and semantic == state['semantic_sha256']:
                state.update(input_fingerprint=hint, checked_at=now)
                atomic_json(root / 'STATE.json', state)
                return {'scanned': True, 'published': False, 'current': str(previous), 'inventory': inventory,
                        'reason': 'material_unchanged'}
            versions = state['versions'] if state else []
            if len(versions) >= config['max_snapshots'] or storage_bytes(root) > config['max_storage_bytes']:
                raise ValueError('collection storage/history budget exceeded; current material is retained')
            name = f'v{len(versions) + 1:08d}'
            destination = root / name
            if destination.exists(): raise ValueError('conflicting collection version')
            atomic_json(root / 'PREPARE.json', {'config_sha256': config_sha, 'version': name,
                'manifest_sha256': receipt['manifest_sha256'],
                'parent_state_sha256': digest(root / 'STATE.json') if state else None})
            stage.rename(destination)
            published = {'schema': 'alc-material-collection-state.v1', 'config_sha256': config_sha,
                'current': name, 'manifest_sha256': receipt['manifest_sha256'], 'semantic_sha256': semantic,
                'input_fingerprint': hint, 'checked_at': now, 'versions': [*versions, name]}
            atomic_json(root / 'STATE.json', published)
            (root / 'PREPARE.json').unlink()
            return {'scanned': True, 'published': True, 'current': str(destination), 'inventory': inventory,
                    'training_executed': False, 'production_eligible': False}
        finally:
            if stage.exists(): shutil.rmtree(stage)
