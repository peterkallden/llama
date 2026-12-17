"""Source-to-reference preparation; never interprets task labels or namespace."""
import json
from artifacts.learning_material import key
from artifacts.provenance import digest, verify_sources


def reference_cases(root, partitions):
    manifest = json.loads((root / 'manifest.json').read_text())
    if manifest.get('schema') != 'alc-learning-material-import.v1' or manifest.get('alc_topology') != 'single_shared':
        raise ValueError('a shared learning-material import is required')
    if digest(root / 'material.jsonl') != manifest['material_sha256']: raise ValueError('imported material changed')
    verify_sources(manifest['sources'], root / 'sources')
    if not partitions or set(partitions.values()) != {'train', 'evaluation'}:
        raise ValueError('explicit train and evaluation source families are required')
    contexts = {}; admitted = []; excluded = []
    for line in (root / 'material.jsonl').read_text().splitlines():
        row = json.loads(line); group = row['group_key']
        if (row['kind'] != 'teaching_relation' or not row['available_for_study'] or
                row['source_payload'].get('positive_only') or group not in partitions):
            excluded.append(row['id']); continue
        source_split = row['split']; split = partitions[group]
        if source_split != 'unassigned' and source_split != split: raise ValueError('producer partition cannot be reassigned')
        admitted.append(row['id'])
        for role, context in row['contexts'].items():
            # Generation length is not part of a prompt-only reference input.
            chat = {name: value for name, value in context['payload'].items() if name != 'n_predict'}
            identity = key(chat); scenario = 'material-' + identity[:24]
            if identity in contexts and contexts[identity]['split'] != split:
                raise ValueError('same context crosses source-family partitions')
            case = contexts.setdefault(identity, {'scenario': scenario, 'split': split, 'chat': chat, 'sources': []})
            case['sources'].append({'material_id': row['id'], 'source_ref': context['source_ref'], 'role': role, 'group': group})
    cases = sorted(contexts.values(), key=lambda row: row['scenario'])
    if not cases or len(cases) > 128: raise ValueError('reference case count is outside observer limits')
    if {row['split'] for row in cases} != {'train', 'evaluation'}: raise ValueError('missing train or held-out contexts')
    return cases, {'admitted_relations': admitted, 'excluded_material': excluded,
        'train_contexts': sum(row['split'] == 'train' for row in cases),
        'evaluation_contexts': sum(row['split'] == 'evaluation' for row in cases),
        'deduplication': 'exact full model input, excluding generation length; aliases retain every source and role',
        'namespace_policy': 'provenance only; one shared learner'}
