"""Incremental snapshots preserve evidence identity, lineage and partition gates."""
import json
from pathlib import Path
import tempfile
import unittest
from artifacts.learning_material import base_record
from artifacts.material_refresh import load_import, refresh_records
from artifacts.provenance import digest
from import_learning_data import run
from test_learning_material import bundle


def record(snapshot='one', namespace='source-one'):
    row = base_record('resources:' + snapshot, 'resource:relation', 'teaching_relation',
                      {'host_approved': True}, {'namespace_id': namespace, 'session_id': 'session'})
    row['source_catalogue'] = '/source/catalogue.cozo'
    row.update(contexts={'conditioned': {'source_ref': 'resource:context', 'payload': {'input': 'question'}}},
               verifier={'kind': 'verifier'}, available_for_study=True)
    return row


class MaterialRefreshTests(unittest.TestCase):
    def test_repeated_snapshots_count_source_once_and_keep_receipts(self):
        rows = refresh_records([[record()], [record('two')]], 5)
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]['source_observations'], ['resources:one', 'resources:two'])
        self.assertEqual(refresh_records([rows, [record('two')]], 5), rows)
        self.assertFalse(rows[0]['residual_training_ready'])
        self.assertEqual(rows[0]['split'], 'unassigned')

    def test_namespaces_are_lineage_in_one_pool(self):
        rows = refresh_records([[record()], [record('two', 'another-source')]], 5)
        self.assertEqual(len(rows), 2)
        self.assertEqual({r['scope']['namespace_id'] for r in rows}, {'source-one', 'another-source'})
        self.assertEqual(len({r['group_key'] for r in rows}), 1)

    def test_separate_catalogues_are_never_joined_by_resource_counter(self):
        first = record(); other = record('two')
        other['source_catalogue'] = '/other/catalogue.cozo'
        self.assertEqual(len(refresh_records([[first], [other]], 5)), 2)

    def test_expiry_never_erases_cached_material(self):
        first = record(); expired = record('two')
        expired.update(contexts={}, verifier=None, available_for_study=False, issues=['expired_resource'])
        row = refresh_records([[first], [expired]], 5)[0]
        self.assertTrue(row['available_for_study'])
        self.assertEqual(row['contexts'], first['contexts'])
        self.assertEqual(row['source_observations'], ['resources:one', 'resources:two'])

    def test_pending_failure_context_survives_expiry_without_becoming_approved(self):
        first = record()
        first.update(kind='observed_recovery', source_payload={'event_kind': 'observed_failure', 'host_approved': False},
                     available_for_study=False, issues=['relation_not_host_approved'])
        first['contexts']['failed'] = dict(first['contexts']['conditioned'])
        expired = {**first, 'source_id': 'resources:two', 'contexts': {}, 'verifier': None,
                   'issues': ['relation_not_host_approved', 'failed:expired_resource']}
        row = refresh_records([[first], [expired]], 5)[0]
        self.assertEqual(row['contexts'], first['contexts'])
        self.assertEqual(row['verifier'], first['verifier'])
        self.assertEqual(row['source_payload'], first['source_payload'])
        self.assertFalse(row['available_for_study'])
        self.assertFalse(row['residual_training_ready'])
        self.assertIn('failed:expired_resource', row['issues'])

    def test_failed_resource_read_has_no_payload_claim(self):
        first = record(); missing = record('two')
        missing.update(source_payload={}, contexts={}, verifier=None, available_for_study=False,
                       model_identity={}, issues=['expired_resource'])
        retained = refresh_records([[first], [missing]], 5)[0]
        self.assertEqual(retained['source_payload'], first['source_payload'])
        self.assertTrue(retained['available_for_study'])
        completed = refresh_records([[missing], [first]], 5)[0]
        self.assertTrue(completed['available_for_study'])

    def test_late_contexts_can_complete_an_observation(self):
        pending = record(); complete = record('two')
        pending.update(contexts={}, verifier=None, available_for_study=False, issues=['missing_context'])
        row = refresh_records([[pending], [complete]], 5)[0]
        self.assertTrue(row['available_for_study'])
        self.assertEqual(row['contexts'], complete['contexts'])

    def test_conflicts_and_budget_rejected(self):
        first = record()
        for field in ('source_payload', 'model_identity', 'split'):
            changed = record('two'); changed[field] = 'changed'
            with self.assertRaisesRegex(ValueError, 'conflicting immutable'):
                refresh_records([[first], [changed]], 5)
        changed = record('two'); changed['contexts']['conditioned']['payload'] = {'input': 'changed'}
        with self.assertRaisesRegex(ValueError, 'conflicting referenced context'):
            refresh_records([[first], [changed]], 5)
        with self.assertRaisesRegex(ValueError, 'row limit'):
            refresh_records([[first, record('two', 'another')]], 1)

    def test_import_command_refreshes_without_training_or_repartitioning(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); source = root / 'source'; bundle(source, split='test')
            run(root / 'first', bundles=[source])
            run(root / 'second', bundles=[source], previous=[root / 'first'])
            rows, _ = load_import(root / 'second', 10, 1024 * 1024)
            self.assertEqual(len(rows), 1)
            self.assertEqual(rows[0]['split'], 'test')
            manifest = json.loads((root / 'second/manifest.json').read_text())
            self.assertFalse(manifest['training_executed'])
            self.assertEqual(manifest['previous_imports'][0]['material_sha256'], digest(root / 'first/material.jsonl'))
            (root / 'second/material.jsonl').write_text('{}\n')
            with self.assertRaisesRegex(ValueError, 'identity mismatch'):
                load_import(root / 'second', 10, 1024 * 1024)


if __name__ == '__main__':
    unittest.main()
