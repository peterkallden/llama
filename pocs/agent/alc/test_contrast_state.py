"""Contrast correction invariants, distinct targets and replay eligibility."""
import copy
import unittest
import numpy as np
from artifacts.predictors import predict
from learning.contrast_state import fit_contrast_states
from learning.positive_state import fit_positive_states
import test_positive_state as positive_state_tests


class ContrastStateTests(unittest.TestCase):
    def fixture(self):
        parameters, binding, pair = positive_state_tests.PositiveStateTests().fixture()
        parameters['encoder'][-1, 0] = .5
        pair.update(kind='cross_context_state_contrast', base_after=[5., 0.], target_after=[6., 0.])
        return parameters, binding, pair

    def test_learns_change_relative_to_parent_not_absolute_teacher(self):
        p, b, pair = self.fixture(); parent = copy.deepcopy(p)
        updated, metrics = fit_contrast_states(p, [pair], [], b, .02)
        self.assertLess(metrics['correction_mse_after'], metrics['correction_mse_before'])
        value = predict(updated, pair['base_before'])[0]
        self.assertGreater(value, 1.4); self.assertLess(value, 1.6)
        for name in p: np.testing.assert_array_equal(p[name], parent[name])
        self.assertEqual(sum(v.nbytes for v in updated.values()), sum(v.nbytes for v in p.values()))
        np.testing.assert_array_equal(updated['decoder'], p['decoder'])

    def test_shared_state_translation_cancels_and_zero_contrast_preserves_parent(self):
        p, b, pair = self.fixture()
        first, _ = fit_contrast_states(p, [pair], [], b, .02)
        pair['base_after'] = [105., 30.]; pair['target_after'] = [106., 30.]
        second, _ = fit_contrast_states(p, [pair], [], b, .02)
        for name in first: np.testing.assert_array_equal(first[name], second[name])
        pair['target_after'] = pair['base_after']
        unchanged, metrics = fit_contrast_states(p, [pair], [], b, .02)
        for name in p: np.testing.assert_array_equal(p[name], unchanged[name])
        self.assertEqual(metrics['correction_mse_after'], 0.)

    def test_rejects_invalid_or_held_targets(self):
        for key, value in [('kind', 'original_reference'), ('partition', 'evaluation'), ('base_after', [1.]),
                           ('target_after', [float('nan'), 0.]), ('view_scenario', 'base'), ('base_capture_sha256', '')]:
            p, b, pair = self.fixture(); pair[key] = value
            with self.assertRaises(ValueError): fit_contrast_states(p, [pair], [], b, .02)
        p, b, pair = self.fixture()
        with self.assertRaises(ValueError): fit_contrast_states(p, [pair, pair], [], b, .02)
        for gain in (0., -1., float('nan')):
            with self.assertRaises(ValueError): fit_contrast_states(p, [pair], [], b, .02, gain)

    def test_replay_is_original_reference_and_full_predictors_supported(self):
        p, b, pair = self.fixture()
        replay = {'id': 'r', 'source': {'kind': 'original_reference', **b}, 'before': [0., 1.], 'after': [.5, 1.]}
        p['raw'] = p.pop('encoder') @ p.pop('decoder')
        _, metrics = fit_contrast_states(p, [pair], [replay], b, .02)
        self.assertEqual(metrics['replay_targets'], 1)
        no_replay, _ = fit_contrast_states(p, [pair], [], b, .02)
        unprotected = float(np.mean((predict(no_replay, replay['before']) - [.5, 0.]) ** 2))
        self.assertLess(metrics['replay_mse_after'], unprotected)
        replay['source']['kind'] = 'cross_context_state_contrast'
        with self.assertRaisesRegex(ValueError, 'original reference'):
            fit_contrast_states(p, [pair], [replay], b, .02)

    def test_orthogonal_parent_error_does_not_make_a_new_learnable_direction(self):
        p, b, pair = self.fixture()
        pair.update(base_after=[1.5, 50.], target_after=[2.5, 60.])
        contrast, _ = fit_contrast_states(p, [pair], [], b, .02)
        positive = copy.deepcopy(pair); positive['kind'] = 'cross_context_state_candidate'
        absolute, _ = fit_positive_states(p, [positive], [], b, .02)
        for name in absolute: np.testing.assert_array_equal(contrast[name], absolute[name])
