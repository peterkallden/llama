"""Long-stream leakage, native batching and lifecycle integration contracts."""
import tempfile
from pathlib import Path
import unittest
import numpy as np
from artifacts.predictors import export_model, load_predictor
from continual_long_stream import advance, native_waves, study_cases, temporal_summary
from learning.sideband import ContinualSideband
from test_continual import BINDING, observation, parameters


class LongStreamTests(unittest.TestCase):
    def test_locked_cases_are_disjoint_and_waves_cover_every_checkpoint(self):
        groups = study_cases()
        self.assertEqual(len(groups['train']), 96)
        self.assertEqual(len(groups['evaluation']), 32)
        self.assertFalse({r['text'] for r in groups['train']} & {r['text'] for r in groups['evaluation']})
        self.assertFalse({r['scenario'] for r in groups['train']} & {r['scenario'] for r in groups['evaluation']})
        self.assertEqual(groups, study_cases())
        # Five-digit sorting prompts exceed the native 64-token capture budget.
        self.assertTrue(all(1000 <= r['task']['n'] < 9990 for rows in groups.values() for r in rows))
        for updates in (4, 5, 12, 64):
            waves = native_waves(updates)
            self.assertEqual([step for wave in waves for step in wave], list(range(1, updates + 1)))
            self.assertTrue(all(2 + 2 * len(wave) <= 12 for wave in waves))
        for updates, size in ((3, 8), (65, 8), (12, 0), (12, 17), (True, 8)):
            with self.assertRaises(ValueError): study_cases(updates, size)

    def test_long_stream_keeps_archives_after_gc_and_restores_replay_rng(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); artifact, initial = export_model(root, 'base', parameters())
            for method, replay in (('without', 0), ('with', 2)):
                learner = ContinualSideband.create(root / method, artifact, BINDING,
                    [observation('seed', [1., 0.], [0., 0.])], replay_capacity=2,
                    replay_sample=replay, max_pending=2, max_versions=4, penalty=.00125 * (2 + replay))
                pinned = learner.open_request(); saved = []
                for step in range(1, 13):
                    rows = [observation(f'{step}-{j}', [float(step), float(j)], [float(j), 0.]) for j in (0, 1)]
                    receipt, event = advance(learner, rows, root / 'archive' / method / str(step), step)
                    saved.append(receipt)
                    self.assertTrue(event['restart_pin_publication_rollback_checked'])
                    self.assertEqual(event['training']['replay_observations'], min(replay, 1 if step == 1 else 2))
                    self.assertLessEqual(len(event['status']['retained_versions']), 4)
                    self.assertEqual(event['status']['pending_observations'], 0)
                self.assertEqual(learner.status()['reference_observations_seen'], 25)
                for receipt in saved:
                    stored = load_predictor(receipt)
                    np.testing.assert_array_equal(stored['decoder'], initial['decoder'])
                    self.assertEqual(receipt['parameter_bytes'], artifact['parameter_bytes'])
                for key in initial: np.testing.assert_array_equal(pinned.parameters[key], initial[key])
                self.assertFalse((root / method / 'versions/v00000000').exists())

    def test_temporal_pooling_counts_exposure_not_repeated_frozen_waves(self):
        def wave(step):
            arms = ('frozen', f'no_replay_s{step}', f'replay_s{step}')
            rows = [{'scenario': scenario, 'arm': arm, 'step': token, 'candidate_choice': 0,
                     'kl_reference_to_candidate': .1 * token}
                    for scenario in ('a', 'b') for arm in arms for token in range(4)]
            report = {'comparisons': rows, 'reference_tasks': {s: {'expected_choice': 0} for s in ('a', 'b')}}
            geometry = {arm: [{'scenario': s, 'residual_mse': .25} for s in ('a', 'b')] for arm in arms}
            return report, geometry
        groups = {'train-00': [wave(1), wave(2)]}
        result = temporal_summary(groups, ['a', 'b'], 2, 1)
        self.assertEqual(result['0']['future']['frozen']['contexts'], 2)
        self.assertEqual(result['0']['seen']['replay']['contexts'], 0)
        self.assertEqual(result['1']['seen']['replay']['contexts'], 1)
        self.assertEqual(result['1']['next_batch']['no_replay']['correct'], 1)
        self.assertEqual(result['2']['future']['replay']['contexts'], 0)
        self.assertEqual(result['2']['seen']['frozen']['correct'], 2)
        self.assertAlmostEqual(result['2']['seen']['frozen']['continuation_kl'], .2)
        report, geometry = groups['train-00'][1]
        report['comparisons'][0]['candidate_choice'] = 1
        with self.assertRaisesRegex(ValueError, 'inconsistent repeated'):
            temporal_summary(groups, ['a', 'b'], 2, 1)
