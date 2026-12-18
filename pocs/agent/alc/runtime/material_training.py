"""Source-to-reference preparation; never interprets task labels or namespace."""
import json
from artifacts.learning_material import key
from artifacts.provenance import digest, verify_sources


def reference_cases(root, partitions, *, tool_output_format=None, case_selection=None, tool_schema_source=None):
    if tool_schema_source is not None and tool_output_format != 'dsl':
        raise ValueError('catalog schema selection requires explicit DSL study mode')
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
            case = contexts.setdefault(identity, {'scenario': scenario, 'split': split, 'producer_split': source_split, 'chat': chat, 'sources': []})
            if source_split != 'unassigned': case['producer_split'] = source_split
            case['sources'].append({'material_id': row['id'], 'source_ref': context['source_ref'], 'role': role, 'group': group})
    cases = sorted(contexts.values(), key=lambda row: row['scenario'])
    if tool_output_format is not None:
        if tool_output_format != 'dsl' or case_selection is None:
            raise ValueError('DSL capture requires an explicit source-case selection; no automatic prompt rewriting')
    if case_selection is not None:
        if not case_selection or len(case_selection) != len(set(case_selection)) or not set(case_selection) <= {c['scenario'] for c in cases}:
            raise ValueError('invalid explicit source-case selection')
        cases = [c for c in cases if c['scenario'] in case_selection]
        if isinstance(case_selection, dict):
            if any(value not in ('train','evaluation') for value in case_selection.values()):
                raise ValueError('invalid explicit case partition')
            for case in cases:
                selected_split = case_selection[case['scenario']]
                if case['producer_split'] != 'unassigned' and selected_split != case['split']:
                    raise ValueError('producer partition cannot be reassigned')
                case['split'] = selected_split
    if tool_output_format is not None:
        for case in cases:
            case['source_scenario'] = case['scenario']
            declared = case['chat'].get('tool_output_format')
            if declared is not None and declared not in ('dsl','compact_dsl'):
                raise ValueError('cannot override a producer-declared output format')
            case['chat']['tool_output_format'] = tool_output_format
            if tool_schema_source is not None:
                if tool_schema_source != 'builtin_catalog': raise ValueError('unsupported schema source')
                case['chat']['tool_schema_source'] = tool_schema_source
            case['scenario'] = 'material-' + key(case['chat'])[:24]
    if not cases or len(cases) > 128: raise ValueError('reference case count is outside observer limits')
    if {row['split'] for row in cases} != {'train', 'evaluation'}: raise ValueError('missing train or held-out contexts')
    return cases, {'admitted_relations': admitted, 'excluded_material': excluded,
        'train_contexts': sum(row['split'] == 'train' for row in cases),
        'evaluation_contexts': sum(row['split'] == 'evaluation' for row in cases),
        'deduplication': 'exact full model input, excluding generation length; aliases retain every source and role',
        'namespace_policy': 'provenance only; one shared learner',
        'source_case_selection': case_selection, 'tool_output_format': tool_output_format, 'tool_schema_source': tool_schema_source,
        'selected_material': sorted({a['material_id'] for c in cases for a in c['sources']})}
