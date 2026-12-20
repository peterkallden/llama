"""Collection state/atomicity contracts without model execution."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from artifacts.provenance import digest
from artifacts.sideband_store import atomic_json
from runtime.material_collection import collect, collection_lock, current_import
from test_learning_material import bundle


def config(root, **options):
    path = root / 'operator collection.json'
    value = {'schema': 'alc-material-collection-config.v1', 'output_root': str(root / 'collected'),
             'bundles': [str(root / 'source')], **options}
    path.write_text(json.dumps(value))
    return path


class MaterialCollectionTests(unittest.TestCase):
    def test_collection_restart_no_duplicate_and_new_data(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            first = collect(settings, now=1)
            self.assertTrue(first['published']); self.assertFalse(first['training_executed'])
            current, state = current_import(root / 'collected')
            self.assertEqual(state['current'], 'v00000001')
            self.assertEqual(collect(settings, now=2)['reason'], 'unchanged')
            bundle(root / 'source', candidate='next')
            second = collect(settings, now=3)
            self.assertTrue(second['published'])
            rows = [json.loads(line) for line in (Path(second['current']) / 'material.jsonl').read_text().splitlines()]
            self.assertEqual(len(rows), 2)
            self.assertTrue(all(not row['residual_training_ready'] for row in rows))
            self.assertTrue((current / 'manifest.json').exists())

    def test_periodic_retry_does_not_publish_unchanged_material(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root, retry_seconds=10)
            collect(settings, now=1)
            result = collect(settings, now=12)
            self.assertTrue(result['scanned']); self.assertFalse(result['published'])
            self.assertEqual(len(current_import(root / 'collected')[1]['versions']), 1)

    def test_unrelated_source_change_does_not_create_material_version(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            collect(settings, now=1)
            path = root / 'source/job.json'; value = json.loads(path.read_text()); value['diagnostic'] = 'updated'
            path.write_text(json.dumps(value))
            self.assertEqual(collect(settings, now=2)['reason'], 'material_unchanged')

    def test_failed_import_never_advances_current(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            collect(settings, now=1); state = (root / 'collected/STATE.json').read_bytes()
            (root / 'source/corpus.jsonl').write_text('{}\n')
            with self.assertRaises(ValueError): collect(settings, now=2)
            self.assertEqual((root / 'collected/STATE.json').read_bytes(), state)
            self.assertFalse(list((root / 'collected').glob('.scan-*')))

    def test_history_budget_retains_current_without_dropping_evidence(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root, max_snapshots=1)
            collect(settings, now=1); current, state = current_import(root / 'collected')
            bundle(root / 'source', candidate='next')
            with self.assertRaisesRegex(ValueError, 'budget'): collect(settings, now=2)
            self.assertEqual(current_import(root / 'collected')[1], state)
            self.assertEqual(digest(current / 'manifest.json'), state['manifest_sha256'])

    def test_interrupted_publication_and_staging_are_recovered(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            def publish(path, value):
                if path.name == 'STATE.json': raise OSError('interrupted')
                atomic_json(path, value)
            with patch('runtime.material_collection.atomic_json', side_effect=publish):
                with self.assertRaises(OSError): collect(settings, now=1)
            self.assertTrue((root / 'collected/v00000001').is_dir())
            (root / 'collected/.scan-abandoned').mkdir()
            self.assertTrue(collect(settings, now=2)['published'])
            self.assertFalse((root / 'collected/.scan-abandoned').exists())

    def test_missing_state_does_not_erase_evidence(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            collect(settings, now=1); current, _ = current_import(root / 'collected')
            (root / 'collected/STATE.json').unlink()
            with self.assertRaisesRegex(ValueError, 'explicit recovery'): collect(settings, now=2)
            self.assertTrue((current / 'material.jsonl').is_file())

    def test_single_writer_tampering_and_configuration_binding(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            collect(settings, now=1)
            with collection_lock(root / 'collected'):
                with self.assertRaisesRegex(RuntimeError, 'already running'): collect(settings, now=2)
            current, _ = current_import(root / 'collected')
            (current / 'material.jsonl').write_text('{}\n')
            with self.assertRaisesRegex(ValueError, 'identity mismatch'): collect(settings, now=2)
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            collect(settings, now=1); config(root, retry_seconds=1)
            with self.assertRaisesRegex(ValueError, 'configuration changed'): collect(settings, now=2)

    def test_invalid_limits_and_overlapping_sources_are_rejected(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source')
            for options in ({'max_rows': True}, {'max_snapshots': 257}, {'output_root': str(root / 'source/collected')}):
                with self.assertRaises(ValueError): collect(config(root, **options))


if __name__ == '__main__':
    unittest.main()
