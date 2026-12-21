"""CTest entry point for source qualification contracts; no model execution."""
from pathlib import Path
import sys
import unittest

try:
    import numpy
except ImportError:
    sys.exit(77)

suite=unittest.defaultTestLoader.discover(str(Path(__file__).parent),pattern='test*qualification*.py')
suite.addTests(unittest.defaultTestLoader.discover(str(Path(__file__).parent),pattern='test_learning_cycle.py'))
suite.addTests(unittest.defaultTestLoader.discover(str(Path(__file__).parent),pattern='test_repair_session.py'))
suite.addTests(unittest.defaultTestLoader.discover(str(Path(__file__).parent),pattern='test_repair_stream.py'))
suite.addTests(unittest.defaultTestLoader.discover(str(Path(__file__).parent),pattern='test_study_inputs.py'))
suite.addTests(unittest.defaultTestLoader.discover(str(Path(__file__).parent),pattern='test_learning_source_native.py'))
sys.exit(0 if unittest.TextTestRunner(verbosity=1).run(suite).wasSuccessful() else 1)
