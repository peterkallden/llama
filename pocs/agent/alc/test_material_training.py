"""Reference capture completeness, source grouping and namespace-independent training input."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
import numpy as np
from artifacts.captures import load, read_reference_capture
from artifacts.provenance import digest, snapshot_sources
from runtime.material_training import reference_cases


def material(root, rows):
    root.mkdir(exist_ok=True)
    (root / 'material.jsonl').write_text(''.join(json.dumps(row) + '\n' for row in rows))
    sources = snapshot_sources(root)
    (root / 'manifest.json').write_text(json.dumps({'schema': 'alc-learning-material-import.v1',
        'alc_topology': 'single_shared', 'sources': sources, 'material_sha256': digest(root / 'material.jsonl')}))


def row(identity, group, prompt, namespace='ns'):
    return {'id': identity, 'kind': 'teaching_relation', 'available_for_study': True, 'split': 'unassigned',
        'group_key': group, 'scope': {'namespace_id': namespace}, 'source_payload': {'positive_only': False},
        'contexts': {'conditioned': {'source_ref': identity + '/context', 'payload': {'prompt': prompt, 'n_predict': 64}}}}


class MaterialTrainingTests(unittest.TestCase):
    def test_exact_inputs_deduplicate_across_namespaces_and_keep_tools(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            rows = [row('a', 'training', 'question', 'first'), row('b', 'training', 'question', 'second'), row('c', 'held-out', 'other')]
            for item in rows[:2]: item['contexts']['conditioned']['payload']['tools'] = [{'type': 'function', 'function': {'name': 'tool', 'parameters': {'type': 'object'}}}]
            rows[1]['contexts']['conditioned']['payload']['n_predict'] = 128
            material(root, rows)
            cases, coverage = reference_cases(root, {'training': 'train', 'held-out': 'evaluation'})
            self.assertEqual(len(cases), 2)
            self.assertEqual(coverage['train_contexts'], 1)
            train = next(case for case in cases if case['split'] == 'train')
            self.assertEqual(len(train['sources']), 2)
            self.assertEqual(train['chat']['tools'], rows[0]['contexts']['conditioned']['payload']['tools'])
            self.assertNotIn('n_predict', train['chat'])

    def test_same_context_and_existing_partition_cannot_leak(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); material(root, [row('a', 'train', 'same'), row('b', 'held', 'same')])
            with self.assertRaisesRegex(ValueError, 'crosses'): reference_cases(root, {'train': 'train', 'held': 'evaluation'})
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); item = row('a', 'train', 'question'); item['split'] = 'evaluation'
            material(root, [item, row('b', 'held', 'other')])
            with self.assertRaisesRegex(ValueError, 'cannot be reassigned'): reference_cases(root, {'train': 'train', 'held': 'evaluation'})

    def test_positive_only_and_unavailable_material_remain_deferred(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); positive = row('p', 'train', 'positive'); positive['source_payload']['positive_only'] = True
            missing = row('m', 'train', 'missing'); missing['available_for_study'] = False
            material(root, [row('a', 'train', 'question'), row('b', 'held', 'other'), positive, missing])
            cases, coverage = reference_cases(root, {'train': 'train', 'held': 'evaluation'})
            self.assertEqual(len(cases), 2); self.assertEqual(set(coverage['excluded_material']), {'p', 'm'})

    def test_endpoint_layout_requires_full_matching_prefix_and_exact_boundary(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); path = root / 'observed.jsonl'
            prefix = list(range(100))
            records: list[dict[str, object]] = [{'kind': 'manifest', 'schema': 'alc-observations.v1', 'reference_execution': True,
                'layout': 'qwen2-qwen3-endpoint-reference.v1', 'width': 2, 'layers': [0], 'disabled': False,
                'max_prompt_tokens': 128}]
            for operation, before, after in (('attention', [1., 2.], [2., 3.]), ('ffn', [2., 3.], [4., 5.])):
                records.append({'kind': 'observation', 'scenario': 's', 'split': 'train', 'sequence': 0, 'position': 99,
                    'token': 99, 'prefix_tokens': prefix, 'layer': 0, 'operation': operation,
                    'before': before, 'after': after, 'delta': (np.asarray(after) - before).tolist()})
            records.extend([{'kind': 'logits', 'scenario': 's', 'split': 'train', 'position': 99, 'values': [1., 2.]}, {'kind': 'completion', 'scenarios': 1}])
            def save(rows): path.write_text(''.join(json.dumps(row) + '\n' for row in rows))
            save(records); load(path)
            (root / 'provenance.json').write_text(json.dumps({'status': 'complete', 'model_sha256': 'model', 'captures': {'observed': digest(path)}}))
            capture = read_reference_capture(root, 0, 'model', fresh=True)
            self.assertEqual(capture.records['s']['tokens'], prefix)
            invalid = copy.deepcopy(records); invalid[1]['prefix_tokens'] = [123] + prefix[1:]
            save(invalid)
            with self.assertRaisesRegex(ValueError, 'prefix identity'): load(path)
            invalid = copy.deepcopy(records); invalid[2]['position'] = 98
            save(invalid)
            with self.assertRaisesRegex(ValueError, 'capture position'): load(path)

    def test_explicit_dsl_selection_preserves_text_and_source_identity(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            material(root, [row('a', 'train', 'question'), row('b', 'held', 'other')])
            cases, _ = reference_cases(root, {'train':'train','held':'evaluation'})
            with self.assertRaisesRegex(ValueError, 'explicit source-case selection'):
                reference_cases(root, {'train':'train','held':'evaluation'}, tool_output_format='dsl')
            selected, _ = reference_cases(root, {'train':'train','held':'evaluation'},
                tool_output_format='dsl', case_selection=[c['scenario'] for c in cases])
            for new in selected:
                old = next(c for c in cases if c['scenario']==new['source_scenario'])
                self.assertEqual(new['chat']['prompt'], old['chat']['prompt'])
                self.assertNotEqual(new['scenario'], old['scenario'])
                self.assertEqual(new['chat']['tool_output_format'], 'dsl')
            with self.assertRaisesRegex(ValueError, 'invalid explicit source-case selection'):
                reference_cases(root, {'train':'train','held':'evaluation'}, case_selection=['absent'])

    def test_explicit_case_partitions_respect_all_producer_aliases(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            rows = [row('a','train','same'), row('b','train','same'), row('c','held','other')]
            rows[1]['split'] = 'train'
            material(root, rows)
            cases, _ = reference_cases(root, {'train':'train','held':'evaluation'})
            selection = {c['scenario']:'evaluation' for c in cases}
            with self.assertRaisesRegex(ValueError,'producer partition cannot be reassigned'):
                reference_cases(root, {'train':'train','held':'evaluation'}, case_selection=selection)
