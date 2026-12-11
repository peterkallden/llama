"""Bounded evidence capture for the existing lifecycle driver.

Never changes kernel core_pattern or invokes a debugger. Native Linux ELF64
cores are paired only with an unambiguous mapped executable from this execution
workspace. Missing/redirected cores and unsupported formats remain limitations.
"""
import hashlib
import json
from pathlib import Path
import struct

MAX_BYTES = 16 * 1024 * 1024


def _elf(path):
    with path.open('rb') as stream:
        header = stream.read(64)
        if len(header) != 64 or header[:6] != b'\x7fELF\x02\x01':
            return None
        kind = struct.unpack_from('<H', header, 16)[0]
        offset = struct.unpack_from('<Q', header, 32)[0]
        size, count = struct.unpack_from('<HH', header, 54)
        if size < 56 or count > 256 or offset + size * count > path.stat().st_size:
            return None
        segments = []
        for index in range(count):
            stream.seek(offset + index * size)
            item = stream.read(56)
            segments.append((struct.unpack_from('<I', item)[0], struct.unpack_from('<Q', item, 8)[0],
                             struct.unpack_from('<Q', item, 32)[0]))
        return kind, segments


def _mapped_executable(core, work):
    kind, segments = _elf(core)
    if kind != 4:
        return None
    candidates, process = set(), ''
    with core.open('rb') as stream:
        for kind, offset, size in segments:
            if kind != 4 or size > 1024 * 1024:
                continue
            stream.seek(offset)
            notes = stream.read(size)
            index = 0
            while index + 12 <= len(notes):
                names, length, tag = struct.unpack_from('<III', notes, index)
                index += 12 + ((names + 3) & ~3)
                desc = notes[index:index + length]
                index += (length + 3) & ~3
                if len(desc) != length:
                    break
                if tag == 3 and len(desc) >= 56:  # Linux elf_prpsinfo.pr_fname
                    process = desc[40:56].split(b'\0')[0].decode(errors='replace')
                if tag != 0x46494c45 or len(desc) < 16:  # NT_FILE
                    continue
                count = struct.unpack_from('<Q', desc)[0]
                if count > 4096 or 16 + count * 24 > len(desc):
                    continue
                paths = desc[16 + count * 24:].split(b'\0')
                for name in paths[:count]:
                    path = Path(name.decode(errors='replace'))
                    try:
                        if not path.is_absolute() or path.is_symlink():
                            continue
                        path = path.resolve(strict=True)
                        path.relative_to(work)
                        if any(p.is_symlink() for p in path.parents) or not path.is_file():
                            continue
                        data = _elf(path)
                        # Executables have ET_EXEC or a PT_INTERP segment (PIE).
                        if data and (data[0] == 2 or any(p[0] == 3 for p in data[1])):
                            candidates.add(path)
                    except (OSError, ValueError):
                        continue
    if process:
        candidates = {p for p in candidates if p.name[:15] == process[:15]}
    return next(iter(candidates)) if len(candidates) == 1 else None


def capture(work, destination):
    work, destination = Path(work).resolve(), Path(destination)
    if destination.is_symlink():
        raise ValueError('artifact destination cannot be a symlink')
    destination.mkdir(parents=True, exist_ok=True)
    result = {'schema': 'development-evidence.v1', 'artifacts': [], 'crash_bundles': [],
              'limitations': [], 'complete': False}
    used = 0

    def retain(path, name):
        nonlocal used
        if path.is_symlink() or not path.is_file():
            raise ValueError('artifact is not a regular file')
        size = path.stat().st_size
        limit = MAX_BYTES - 65536 - used  # reserve room for bounded bundle manifests
        if size > limit:
            raise ValueError('execution artifact budget exceeded')
        target = destination / name
        target.parent.mkdir(parents=True, exist_ok=True)
        with path.open('rb') as stream:
            data = stream.read(limit + 1)
        if len(data) > limit or len(data) != size:
            raise ValueError('artifact changed during bounded capture')
        target.write_bytes(data)
        digest = hashlib.sha256(data).hexdigest()
        used += size
        item = {'name': name, 'sha256': 'sha256:' + digest, 'size_bytes': size}
        result['artifacts'].append(item)
        return {key: item[key] for key in ('name', 'sha256')}

    for phase in ('configure', 'build', 'test'):
        path = work / (phase + '.log')
        if path.is_file():
            try:
                retain(path, phase + '.log')
            except (OSError, ValueError) as error:
                result['limitations'].append(str(error) + ': ' + path.name)
    count = 0
    for path in work.rglob('*'):
        if path.is_symlink() or not path.is_file() or destination in path.parents:
            continue
        count += 1
        if count > 4096:
            result['limitations'].append('Native core scan exceeded 4096 files')
            break
        try:
            data = _elf(path)
            if not data or data[0] != 4:
                continue
            executable = _mapped_executable(path, work)
            if executable is None:
                result['limitations'].append('Core has no unambiguous mapped execution binary: ' + path.name)
                continue
            name = 'crash-' + str(len(result['crash_bundles']))
            binary = retain(executable, name + '/bin/' + executable.name)
            dump = retain(path, name + '/core')
            bundle = {'schema': 'native-crash-bundle.v1', 'executable': binary, 'dump': dump,
                      'symbols': [], 'original_executable': str(executable),
                      'pairing': 'linux-elf64-core-mapping-within-execution-workspace'}
            # Split debug symbols remain optional evidence; do not rebuild them.
            symbol = executable.with_name(executable.name + '.debug')
            if symbol.is_file():
                bundle['symbols'].append(retain(symbol, name + '/bin/' + symbol.name))
            manifest = destination / (name + '.crash.json')
            manifest.write_text(json.dumps(bundle, indent=2))
            result['crash_bundles'].append(manifest.name)
            if len(result['crash_bundles']) >= 4:
                result['limitations'].append('Native crash bundle limit reached')
                break
        except (OSError, ValueError, struct.error) as error:
            result['limitations'].append('Native capture: ' + str(error))
    if not result['crash_bundles']:
        result['limitations'].append('No usable native core retained. Kernel core routing, limits or a non-crash failure may prevent capture; no host core configuration was changed.')
    return result
