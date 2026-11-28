import importlib.util
import json
import tempfile
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location('availability', Path(__file__).with_name('availability.py'))
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class AvailabilityContract(unittest.TestCase):
    def test_balanced_splits(self):
        with tempfile.NamedTemporaryFile() as file:
            module.generate(file.name)
            with open(file.name) as source:
                rows = [json.loads(line) for line in source]
        self.assertEqual(len({r['id'] for r in rows}), 33)
        for split in ['train', 'calibration', 'test']:
            subset = [r for r in rows if r['id'].startswith(split+'-')]
            self.assertEqual(sum(r['expected']=='The bag.' for r in subset), len(subset)//2)
            for row in subset:
                self.assertEqual(row['user'].count(row['update_text']), 1)

    def test_normalization(self):
        self.assertEqual(module.features([3, 4]), [0.6, 0.8, 1.0])
        with self.assertRaises(ValueError):
            module.features([0, 0])


if __name__ == '__main__':
    unittest.main()
