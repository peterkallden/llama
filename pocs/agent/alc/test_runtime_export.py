"""Deployment export preserves predictor math and never changes activation."""
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import sys
try:
    import numpy as np
except ImportError:
    sys.exit(77)
from artifacts.predictors import export_model, predict
from export_runtime import export_runtime
from learning.sideband import ContinualSideband


class RuntimeExportTest(unittest.TestCase):
    def test_published_snapshot_layout_and_math(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            parameters = {'input_mean': np.array([1., -1.], dtype=np.float32),
                          'input_scale': np.float32(2),
                          'encoder': np.array([[2.], [3.], [.5]], dtype=np.float32),
                          'decoder': np.array([[4., -2.]], dtype=np.float32),
                          'target_mean': np.array([10., 20.], dtype=np.float32)}
            artifact, _ = export_model(root, 'seed', parameters)
            binding = {'architecture': 'qwen2', 'operation': 'ffn_residual', 'width': 2,
                       'layer': 0, 'model_sha256': hashlib.sha256(b'reference').hexdigest()}
            learner = ContinualSideband.create(root/'store', artifact, binding)
            state_before = (root/'store/STATE.json').read_bytes()
            receipt = export_runtime(root/'store', root/'runtime.json')
            self.assertEqual(receipt['version'], 'v00000000')
            self.assertEqual(receipt['artifact_sha256'], hashlib.sha256((root/'runtime.json').read_bytes()).hexdigest())
            self.assertEqual(state_before, (root/'store/STATE.json').read_bytes())
            doc = json.loads((root/'runtime.json').read_text())
            self.assertEqual(doc['binding'], binding)
            p = doc['parameters']
            for before in [np.array([3., 1.]), np.array([1., -1.])]:
                normalized = (before - p['input_mean'])/p['input_scale'][0]
                latent = np.asarray(p['encoder']).reshape(1, 2) @ normalized + p['encoder_bias']
                actual = np.asarray(p['decoder']).reshape(2, 1) @ latent + p['target_mean']
                np.testing.assert_allclose(actual, predict(parameters, before), rtol=0, atol=1e-6)
            with self.assertRaises(FileExistsError):
                export_runtime(root/'store', root/'runtime.json')
            # Hash verification is inherited from the version store.
            params_file = root/'store/versions/v00000000/parameters.npz'
            params_file.write_bytes(params_file.read_bytes()+b'changed')
            with self.assertRaises(ValueError):
                export_runtime(root/'store', root/'changed.json')


if __name__ == '__main__':
    unittest.main()
