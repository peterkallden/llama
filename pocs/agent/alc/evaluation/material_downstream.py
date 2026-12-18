"""Validate complete unlabeled downstream records; no task truth or acceptance gates."""
import json
from collections import Counter
import numpy as np


def summarize_material(path, cases, cached_logits, arms, horizon):
    comparisons = {}; responses = {}; references = {}; replay = {}; checkpoint = {}
    manifest = completion = None
    expected = {c['scenario']: c['split'] for c in cases}
    for line in path.read_text().splitlines():
        row = json.loads(line); kind = row['kind']
        if completion is not None: raise ValueError('records after completion')
        if kind == 'manifest':
            if manifest is not None or comparisons: raise ValueError('misplaced manifest')
            manifest = row; continue
        if manifest is None: raise ValueError('missing manifest')
        if kind == 'completion': completion = row; continue
        scenario = row['scenario']
        if scenario not in expected: raise ValueError('unknown scenario')
        if 'split' in row and row['split'] != expected[scenario]: raise ValueError('changed partition')
        if kind == 'comparison': target = comparisons; key = (scenario, row['arm'], row['step'])
        elif kind == 'response':
            target = responses; key = (scenario, row['arm'])
            if 'tool_parse_valid' in row:
                if (type(row['tool_parse_valid']) is not bool or not isinstance(row.get('tool_parse_error'), str) or
                        (row['tool_parse_valid'] and not isinstance(row.get('tool_call'), dict)) or
                        (not row['tool_parse_valid'] and not row['tool_parse_error'])):
                    raise ValueError('invalid DSL parser receipt')
        elif kind == 'reference_logits': target = references; key = scenario
        elif kind == 'replay_check': target = replay; key = scenario
        elif kind == 'checkpoint_check': target = checkpoint; key = scenario
        else: raise ValueError('unexpected downstream record')
        if key in target: raise ValueError('duplicate downstream record')
        target[key] = row
    if completion is None or completion['scenarios'] != len(expected): raise ValueError('incomplete downstream execution')
    if set(comparisons) != {(s,a,k) for s in expected for a in arms for k in range(horizon+1)}:
        raise ValueError('incomplete comparison coverage')
    if set(responses) != {(s,a) for s in expected for a in ['original', *arms]}:
        raise ValueError('incomplete response coverage')
    if any(set(rows) != set(expected) for rows in (references, replay, checkpoint)): raise ValueError('missing reference checks')
    for s in expected:
        if references[s]['values'] != cached_logits[s]: raise ValueError('cached original logits differ')
        if replay[s]['logit_max_abs'] != 0 or checkpoint[s]['logit_max_abs'] != 0: raise ValueError('reference replay differs')
        if responses[s,'identity']['tokens'] != responses[s,'original']['tokens']: raise ValueError('identity response differs')
        for step in range(horizon+1):
            row = comparisons[s,'identity',step]
            if row['logit_max_abs'] != 0 or row['kl_reference_to_candidate'] != 0: raise ValueError('identity trajectory differs')
    groups = {}
    for split in sorted(set(expected.values())):
        ids = [s for s,p in expected.items() if p == split]; groups[split] = {}
        for arm in arms:
            steps = []
            for k in range(horizon+1):
                rows = [comparisons[s,arm,k] for s in ids]
                steps.append({'step': k, **{name: float(np.mean([r[name] for r in rows])) for name in
                    ('kl_reference_to_candidate','logit_rmse','logit_max_abs','top1_agreement','top10_overlap')}})
            groups[split][arm] = {'contexts':len(ids), 'steps':steps,
                'responses_identical_to_original':sum(responses[s,arm]['tokens'] == responses[s,'original']['tokens'] for s in ids),
                'response_stops':dict(Counter(responses[s,arm]['stop'] for s in ids)),
                'dsl_parser':{'checked':sum('tool_parse_valid' in responses[s,arm] for s in ids),
                    'valid':sum(responses[s,arm].get('tool_parse_valid') is True for s in ids),
                    'meaning':'shared model-output codec acceptance; no task correctness or tool execution'}}
    return {'cohorts':groups, 'responses':list(responses.values()), 'comparisons':list(comparisons.values()),
        'cached_original_logits_identical':True, 'identity_replay_and_responses_identical':True,
        'execution':manifest, 'elapsed_native_seconds':completion['elapsed_seconds']}
