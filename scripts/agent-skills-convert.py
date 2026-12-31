#!/usr/bin/env python3
"""Deterministically validate Agent Skills and build a llama-agent package.

This command reads files only; importing or executing a script is a separate host
operation. Requires PyYAML. Output includes immutable, hash-checked file contents.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import sys
import yaml

MAX_FILES = 512
MAX_BYTES = 16 * 1024 * 1024
CONVERTER = 'agent-skills-v1'


class UniqueLoader(yaml.SafeLoader):
    pass


def mapping(loader, node, deep=False):
    result = {}
    for key_node, value_node in node.value:
        key = loader.construct_object(key_node, deep=deep)
        if not isinstance(key, str) or key in result:
            raise ValueError('frontmatter keys must be unique strings')
        result[key] = loader.construct_object(value_node, deep=deep)
    return result


UniqueLoader.add_constructor(yaml.resolver.BaseResolver.DEFAULT_MAPPING_TAG, mapping)


def read_skill(root):
    if root.is_symlink():
        raise ValueError(f'{root}: symbolic skill directories are unsupported')
    files = []
    total = 0
    for path in sorted(root.rglob('*')):
        if path.is_symlink():
            raise ValueError(f'{path}: symbolic links are unsupported')
        if path.is_dir():
            continue
        if not path.is_file():
            raise ValueError(f'{path}: only ordinary files are supported')
        relative = path.relative_to(root).as_posix()
        if any(c in relative for c in ('\\', ':', '\x00')) or len(relative) > 1024:
            raise ValueError(f'{path}: path is not portable inside a skill package')
        size = path.stat().st_size
        if len(files) >= MAX_FILES or total + size > MAX_BYTES:
            raise ValueError(f'{root}: skill exceeds 512 files or 16 MiB')
        data = path.read_bytes()
        total += len(data)
        if total > MAX_BYTES:
            raise ValueError(f'{root}: skill changed or exceeds 16 MiB')
        files.append({'path': path.relative_to(root).as_posix(),
                      'sha256': hashlib.sha256(data).hexdigest(),
                      'content_base64': base64.b64encode(data).decode('ascii')})
    skill = next((f for f in files if f['path'] == 'SKILL.md'), None)
    if skill is None:
        raise ValueError(f'{root}: missing SKILL.md')
    text = base64.b64decode(skill['content_base64']).decode('utf-8-sig')
    lines = text.splitlines(keepends=True)
    if not lines or lines[0].strip() != '---':
        raise ValueError(f'{root}: missing YAML frontmatter')
    end = next((i for i in range(1, len(lines)) if lines[i].strip() == '---'), None)
    if end is None:
        raise ValueError(f'{root}: unterminated YAML frontmatter')
    meta = yaml.load(''.join(lines[1:end]), Loader=UniqueLoader)
    if not isinstance(meta, dict):
        raise ValueError(f'{root}: frontmatter must be a mapping')
    name = meta.get('name')
    if not isinstance(name, str) or not re.fullmatch(r'[a-z0-9]+(?:-[a-z0-9]+)*', name) or len(name) > 64 or name != root.name:
        raise ValueError(f'{root}: invalid name or directory/name mismatch')
    for key, bound, required in [('description', 1024, True), ('compatibility', 500, False)]:
        if required or key in meta:
            value = meta.get(key)
            if not isinstance(value, str) or not value.strip() or len(value) > bound:
                raise ValueError(f'{root}: invalid {key}')
    for key in ('license', 'allowed-tools'):
        if key in meta and not isinstance(meta[key], str):
            raise ValueError(f'{root}: {key} must be a string')
    if 'metadata' in meta and (not isinstance(meta['metadata'], dict) or
            any(not isinstance(k, str) or not isinstance(v, str) for k, v in meta['metadata'].items())):
        raise ValueError(f'{root}: metadata must map strings to strings')
    # Reject YAML-specific objects that cannot be preserved in the package.
    json.dumps(meta, allow_nan=False)
    body = ''.join(lines[end + 1:])
    return name, meta, body, files


def convert(directory, library, exclude=()):
    if directory.is_symlink() or not directory.is_dir():
        raise ValueError('skill source must be an ordinary directory')
    roots = [directory] if (directory / 'SKILL.md').exists() else [
        p for p in sorted(directory.iterdir()) if p.is_dir() and (p / 'SKILL.md').exists()]
    if not roots:
        raise ValueError('no immediate skill directories found')
    if len(exclude)>512 or len(set(exclude))!=len(exclude) or any(
            not isinstance(name,str) or len(name)>64 or not re.fullmatch(r'[a-z0-9]+(?:-[a-z0-9]+)*',name) for name in exclude):
        raise ValueError('exclude requires unique valid skill names')
    roots = [root for root in roots if root.name not in exclude]
    package = {'schema_version': 3, 'name': library, 'version': CONVERTER,
               'procedures': [], 'blueprints': [], 'workflows': [], 'artifact_profiles': [], 'skill_bundles': []}
    names = set()
    for root in roots:
        name, metadata, body, files = read_skill(root)
        if name in names:
            raise ValueError('duplicate skill identity: ' + name)
        names.add(name)
        chunks = []
        remaining = body.encode('utf-8')
        while remaining:
            part = remaining[:8192].decode('utf-8', errors='ignore')
            chunks.append(part)
            remaining = remaining[len(part.encode('utf-8')):]
        if not chunks:
            chunks = ['Read the packaged SKILL.md metadata for the selected skill.']
        procedure_refs = []
        for index, chunk in enumerate(chunks):
            procedure_id = name if len(chunks) == 1 else f'{name}.instructions-{index:04d}'
            procedure_refs.append(procedure_id)
            package['procedures'].append({'id': procedure_id, 'summary': metadata['description'], 'content': chunk,
                                          'importance': 0.8, 'confidence': 1.0})
        package['blueprints'].append({'id': name, 'selection_description': metadata['description'],
            'purpose': metadata['description'], 'goal': 'Apply the selected skill to the current user task.',
            'success_criteria': 'Complete the requested task with observed results and disclose limitations.',
            'procedure_refs': procedure_refs, 'steps': [{'id': 'apply', 'title': 'Apply skill',
                'objective': 'Follow the skill procedure using authorized tools and report observed results.'}]})
        package['skill_bundles'].append({'id': name, 'metadata': metadata, 'files': files})
    canonical = json.dumps(package, sort_keys=True, ensure_ascii=False, separators=(',', ':'), allow_nan=False)
    package['version'] = hashlib.sha256(canonical.encode()).hexdigest()
    for blueprint in package['blueprints']:
        blueprint['source_revision'] = package['version']
    return package


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path)
    parser.add_argument('--library', default='external-skills')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--emit-package', action='store_true')
    parser.add_argument('--exclude', action='append', default=[])

    args = parser.parse_args()
    try:
        package = convert(args.directory, args.library, args.exclude)
        if args.output:
            args.output.write_text(json.dumps(package, indent=2, ensure_ascii=False) + '\n')
        elif args.emit_package:
            print(json.dumps(package, ensure_ascii=False))
        else:
            print(json.dumps({'valid': True, 'name': package['name'], 'version': package['version'],
                              'skills': [x['id'] for x in package['skill_bundles']]}))
    except (ValueError, OSError, UnicodeError, TypeError, RecursionError, yaml.YAMLError) as error:
        print(str(error), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
