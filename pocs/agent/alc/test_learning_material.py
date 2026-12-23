"""Import actual producer contracts without training or changing source stores."""
import copy
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
from artifacts.learning_material import merge_records, offline_records, resource_record, inventory
from artifacts.provenance import digest
from import_learning_data import run
from runtime.material_sources import ResourceReader, json_object, offline_bundle, producer_identity


def bundle(root, objective='sft', split='train', group='group', candidate='candidate'):
    root.mkdir(parents=True, exist_ok=True)
    row = {'candidate_id': candidate, 'source': 'user_correction', 'provenance': 'observed_model_behavior',
        'split': split, 'teaching_key': group, 'transaction_ids': ['transaction:' + candidate], 'replay': False,
        'redaction': {'policy_id': 'policy', 'method': 'host', 'status': 'caller_asserted'}}
    row.update({'input': 'question', 'target': 'answer'} if objective == 'sft' else
        {'prompt': 'question', 'chosen': 'answer', 'rejected': 'wrong'})
    data = (json.dumps(row) + '\n').encode(); (root / 'corpus.jsonl').write_bytes(data)
    manifest = {'schema_version': 1, 'objective': objective, 'candidate_ids': [candidate],
        'split_counts': {split: 1}, 'held_out_candidate_ids': [], 'replay_candidate_ids': [],
        'redaction_policy_id': 'policy', 'jsonl_hash': producer_identity(data)}
    text = json.dumps(manifest).encode(); (root / 'corpus-manifest.json').write_bytes(text)
    identity = producer_identity(text + b'\n' + data)
    (root / 'job.json').write_text(json.dumps({'objective': objective, 'corpus_bundle_hash': identity,
        'corpus_revision_id': 'learning://corpus/' + identity}))
    return row


def resource(root, uri, payload, scope='session', namespace='ns', session='session', project='project', expiry=0, purpose='context'):
    data = json.dumps(payload).encode(); checksum = hashlib.sha256(data).hexdigest()
    path = root / 'blobs' / 'sha256' / checksum[:2] / checksum[2:4] / checksum
    path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(data)
    return {'uri': uri, 'scope': scope, 'namespace_id': namespace, 'session_id': session,
        'project_id': project, 'turn_id': 'turn', 'expires_at': expiry, 'sha256': checksum, 'purpose': purpose}


class LearningMaterialTests(unittest.TestCase):
    def test_sft_and_dpo_preserve_text_partition_and_source_status(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            for objective in ('sft', 'dpo'):
                folder = root / objective; original = bundle(folder, objective, split='test')
                manifest, rows, bound = offline_bundle(folder)
                imported = offline_records('source', manifest, rows)[0]
                self.assertEqual(imported['source_payload'], original)
                self.assertEqual(imported['split'], 'test')
                self.assertEqual(imported['kind'], 'text_' + objective)
                self.assertFalse(imported['residual_training_ready'])
                self.assertTrue(imported['available_for_study'])
                self.assertTrue(all(digest(path) == sha for path, sha in bound.items()))

    def test_recorded_context_metadata_survives_without_reclassifying_forced_context(self):
        with tempfile.TemporaryDirectory() as name:
            root=Path(name)
            context=resource(root,'ctx',{'schema':'flydelta-learning-context.v1','capture_mode':'model_generation',
                'chat':{'prompt':'exact','tool_output_format':'dsl','tool_presentation_prepared':True,'model_tools':[{'name':'tool'}]}})
            verifier=resource(root,'verify',{'semantic_kind':'dataset_operation'})
            payload={'kind':'flydelta_teaching_relation','schema_version':2,'host_approved':True,'status':'resolved','positive_only':True,
                'conditioned_ref':'ctx','verifier_ref':'verify','task_fingerprint':'task',
                'learning_source':{'schema':'flydelta-learning-source.v1','source_class':'controlled_experiment',
                    'producer_split':'evaluation','family':'semantic-family','task_key':'task'}}
            relation=resource(root,'rel',payload,purpose='flydelta_teaching_relation')
            row=resource_record('source',relation,ResourceReader([context,verifier,relation],root))
            self.assertTrue(row['available_for_study']);self.assertEqual(row['split'],'evaluation')
            self.assertEqual(row['source_class'],'controlled_experiment');self.assertEqual(row['group_key'],'semantic-family')
            self.assertEqual(row['contexts']['conditioned']['payload']['prompt'],'exact')
            self.assertIn('producer_payload',row['contexts']['conditioned'])
            forced=resource(root,'ctx',{'capture_mode':'host.forced_context.v1','messages':[{'role':'assistant','content':'known answer'}]})
            row=resource_record('source',relation,ResourceReader([forced,verifier,relation],root))
            self.assertFalse(row['available_for_study']);self.assertTrue(any('typed_context_adapter_required' in issue for issue in row['issues']))

    def test_failure_context_and_explicit_recovery_history_are_retained(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            failed = resource(root, 'failed-context', {'prompt': 'original failed request'})
            positive = resource(root, 'positive-context', {'prompt': 'later corrected request'})
            payload = {'kind': 'flydelta_observed_recovery', 'schema_version': 1,
                'event_kind': 'observed_failure', 'conditioned_ref': 'failed-context',
                'host_approved': False, 'status': 'observed', 'failure_code': 'invalid_argument'}
            failure = resource(root, 'failure-event', payload, purpose='flydelta_observed_recovery')
            failure.update(source_provider='flydelta', source_tool='flydelta_observed_recovery')
            row = resource_record('source', failure, ResourceReader([failed, failure], root))
            self.assertEqual(row['contexts']['failed']['payload']['prompt'], 'original failed request')
            self.assertEqual(row['source_payload'], payload)
            self.assertFalse(row['available_for_study'])
            self.assertFalse(row['residual_training_ready'])
            recovery_payload = {**payload, 'event_kind': 'observed_recovery',
                'conditioned_ref': 'positive-context', 'failed_context_ref': 'failed-context',
                'failed_event_ref': 'failure-event'}
            recovery = resource(root, 'recovery-event', recovery_payload, purpose='flydelta_observed_recovery', session='later-session')
            recovery.update(source_provider='flydelta', source_tool='flydelta_observed_recovery')
            row = resource_record('source', recovery, ResourceReader([failed, positive, failure, recovery], root))
            self.assertEqual(row['contexts']['failed']['source_ref'], 'failed-context')
            self.assertEqual(row['contexts']['conditioned']['payload']['prompt'], 'later corrected request')
            self.assertEqual(row['source_payload']['failed_event_ref'], 'failure-event')
            self.assertNotIn('baseline', row['contexts'])
            self.assertFalse(row['available_for_study'])
            self.assertFalse(row['residual_training_ready'])
            recovery_payload.pop('failed_context_ref')
            unlinked = resource(root, 'unlinked', recovery_payload, purpose='flydelta_observed_recovery')
            unlinked.update(source_provider='flydelta', source_tool='flydelta_observed_recovery')
            row = resource_record('source', unlinked, ResourceReader([positive, unlinked], root))
            self.assertNotIn('failed', row['contexts'])

    def test_missing_optional_failure_history_does_not_block_positive_only_material(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            context = resource(root, 'positive-context', {'prompt': 'verified positive request'})
            payload = {'kind': 'flydelta_verified_execution', 'schema_version': 1,
                'conditioned_ref': 'positive-context', 'failed_context_ref': 'missing-history',
                'host_approved': True, 'status': 'resolved', 'positive_only': True}
            positive = resource(root, 'positive', payload, purpose='flydelta_verified_execution')
            positive.update(source_provider='flydelta', source_tool='flydelta_verified_execution')
            row = resource_record('source', positive, ResourceReader([context, positive], root))
            self.assertTrue(row['available_for_study'], row['issues'])
            self.assertEqual(row['issues'], [])
            self.assertTrue(row['history_issues'])
            self.assertEqual(set(row['contexts']), {'conditioned'})
            self.assertFalse(row['residual_training_ready'])

    def test_atomic_import_keeps_sources_unchanged_and_deduplicates_bundle(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); source = root / 'source'; bundle(source)
            original = {p.name: p.read_bytes() for p in source.iterdir()}
            output = root / 'output'; summary = run(output, bundles=[source, source])
            self.assertEqual(summary['records'], 1)
            self.assertEqual(summary['residual_training_ready'], 0)
            for filename, data in original.items(): self.assertEqual((source / filename).read_bytes(), data)
            with self.assertRaisesRegex(ValueError, 'already exists'): run(output, bundles=[source])
            manifest = json.loads((output / 'manifest.json').read_text())
            self.assertEqual(manifest['material_sha256'], digest(output / 'material.jsonl'))
            self.assertEqual(manifest['alc_topology'], 'single_shared')

    def test_corruption_and_job_mismatch_reject_entire_import(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); source = root / 'source'; bundle(source)
            (source / 'corpus.jsonl').write_text('{}\n')
            with self.assertRaisesRegex(ValueError, 'identity mismatch'): run(root / 'out', bundles=[source])
            self.assertFalse((root / 'out').exists())
            self.assertFalse(list(root.glob('.out-*')))
            bundle(source); (source / 'job.json').write_text('{}')
            with self.assertRaisesRegex(ValueError, 'job/corpus'): offline_bundle(source)

    def test_same_family_or_prompt_cannot_cross_partitions(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); a = root / 'a'; b = root / 'b'
            bundle(a); bundle(b, split='test', candidate='different')
            with self.assertRaisesRegex(ValueError, 'family crosses'): run(root / 'out', bundles=[a, b])
            bundle(b, split='test', group='different', candidate='different')
            with self.assertRaisesRegex(ValueError, 'prompt crosses'): run(root / 'out', bundles=[a, b])

    def test_explicit_holdout_and_replay_exclusions_are_preserved(self):
        with tempfile.TemporaryDirectory() as name:
            source = Path(name); bundle(source)
            p = source / 'corpus-manifest.json'; m = json.loads(p.read_text()); m['held_out_candidate_ids'] = ['candidate']; p.write_text(json.dumps(m))
            with self.assertRaisesRegex(ValueError, 'held-out'): offline_bundle(source)
            bundle(source); m = json.loads(p.read_text()); m['replay_candidate_ids'] = ['candidate']; p.write_text(json.dumps(m))
            with self.assertRaisesRegex(ValueError, 'replay'): offline_bundle(source)

    def test_duplicate_keys_nonfinite_and_limits_are_rejected(self):
        for text in ('{"a":1,"a":2}', '{"x":NaN}', '{"x":1e999}', '[]'):
            with self.assertRaises(ValueError): json_object(text)
        with tempfile.TemporaryDirectory() as name:
            source = Path(name); bundle(source)
            with self.assertRaisesRegex(ValueError, 'byte limit'): offline_bundle(source, max_bytes=1)
            with self.assertRaisesRegex(ValueError, 'row limit'): offline_bundle(source, max_rows=0)
            with self.assertRaisesRegex(ValueError, 'at least one'): run(source / 'out')

    def test_flydelta_relation_resolves_text_and_keeps_scope_semantics(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            payload = {'kind': 'flydelta_teaching_relation', 'schema_version': 1, 'host_approved': True,
                'status': 'resolved', 'teaching_key': 'concept', 'conditioned_ref': 'context', 'verifier_ref': 'verifier',
                'scope': {'namespace_id': 'ns', 'session_id': 'session', 'project_id': 'legacy-project', 'turn_id': 'legacy-turn'}}
            descriptors = [resource(root, 'context', {'prompt': 'instruction with evidence'}),
                resource(root, 'verifier', {'expected_decision': {'key': 'value'}}),
                resource(root, 'relation', payload, purpose='flydelta_teaching_relation')]
            reader = ResourceReader(descriptors, root)
            row = resource_record('source', descriptors[-1], reader)
            self.assertTrue(row['available_for_study'])
            self.assertEqual(row['contexts']['conditioned']['payload']['prompt'], 'instruction with evidence')
            self.assertEqual(row['split'], 'unassigned')
            self.assertFalse(row['residual_training_ready'])
            self.assertEqual(row['source_scope'], payload['scope'])
            self.assertNotIn('before', row); self.assertNotIn('after', row)
            self.assertEqual(inventory([row])['residual_training_ready'], 0)

    def test_one_shared_alc_resolves_namespaces_but_reports_missing_references(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); payload = {'kind': 'flydelta_teaching_relation', 'schema_version': 1,
                'host_approved': True, 'status': 'resolved', 'baseline_ref': 'missing', 'conditioned_ref': 'other'}
            descriptors = [resource(root, 'other', {'prompt': 'private'}, namespace='other'),
                resource(root, 'relation', payload, purpose='flydelta_teaching_relation')]
            row = resource_record('source', descriptors[-1], ResourceReader(descriptors, root))
            self.assertFalse(row['available_for_study'])
            self.assertIn('baseline:missing_resource', row['issues'])
            self.assertEqual(row['contexts']['conditioned']['payload']['prompt'], 'private')
            self.assertEqual(row['scope']['namespace_id'], 'ns')

    def test_layer_vectors_are_not_relabelled_as_residual_training_targets(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            for kind in ('flydelta_concept_trajectory', 'flydelta_positive_capture'):
                payload = {'kind': kind, 'schema_version': 2, 'baseline': [1., 2.], 'conditioned': [3., 4.],
                    'control': [2., 2.], 'aligned': True, 'conditioned_host_verified': True,
                    'values': [3., 4.], 'host_authorized': True, 'learning_eligible': False, 'positive_only': True}
                descriptor = resource(root, kind, payload, purpose=kind)
                row = resource_record('source', descriptor, ResourceReader([descriptor], root))
                self.assertTrue(row['available_for_study'])
                self.assertFalse(row['residual_training_ready'])
                self.assertFalse(row['source_payload']['learning_eligible'])
                self.assertNotIn('before', row)
            payload['values'] = [1., 'bad']
            descriptor = resource(root, 'invalid', payload, purpose=kind)
            row = resource_record('source', descriptor, ResourceReader([descriptor], root))
            self.assertIn('invalid_positive_vector', row['issues'])

    def test_resource_integrity_expiry_and_total_budget(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); row = resource(root, 'uri', {'prompt': 'value'}, expiry=5)
            with self.assertRaisesRegex(ValueError, 'expired'): ResourceReader([row], root, now=6).read('uri')
            with self.assertRaisesRegex(RuntimeError, 'budget'):
                ResourceReader([row], root, max_total_bytes=1).read('uri')
            with self.assertRaisesRegex(ValueError, 'duplicate resource'):
                ResourceReader([row, row], root)
            checksum = row['sha256']; path = root / 'blobs/sha256' / checksum[:2] / checksum[2:4] / checksum
            path.write_text('{}')
            with self.assertRaisesRegex(ValueError, 'integrity'): ResourceReader([row], root).read('uri')

    def test_conflicting_material_identity_is_rejected(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root); m, rows, _ = offline_bundle(root)
            row = offline_records('source', m, rows)[0]; changed = copy.deepcopy(row); changed['split'] = 'test'
            with self.assertRaisesRegex(ValueError, 'conflicting material'): merge_records([row, changed])

    def test_namespace_never_splits_the_shared_semantic_family(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); payload = {'kind': 'flydelta_teaching_relation', 'schema_version': 1,
                'host_approved': True, 'status': 'resolved', 'teaching_key': 'same-concept', 'conditioned_ref': 'context'}
            descriptors = [resource(root, 'context', {'prompt': 'shared knowledge'}, namespace='context-ns')]
            descriptors += [resource(root, ns, payload, namespace=ns, purpose='flydelta_teaching_relation') for ns in ('first', 'second')]
            reader = ResourceReader(descriptors, root)
            rows = [resource_record('source', d, reader) for d in descriptors[1:]]
            self.assertTrue(all(row['available_for_study'] for row in rows))
            self.assertEqual(inventory(rows)['semantic_groups'], 1)
            self.assertEqual(set(inventory(rows)['by_source_namespace']), {'first', 'second'})
