"""Actual adaptation-worker collection/watch tests; no model execution."""
import ctypes
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest
from runtime.material_collection import current_import
from test_learning_material import bundle, resource
from test_material_collection import config

WORKER = os.environ.get('ALC_COLLECTION_WORKER')
COZO = os.environ.get('ALC_COLLECTION_COZO_LIBRARY')
if '--worker' in sys.argv:
    index = sys.argv.index('--worker')
    WORKER = sys.argv[index + 1]
    del sys.argv[index:index + 2]
COLLECTOR = Path(__file__).with_name('collect_learning_data.py')


def command(queue, settings):
    assert WORKER is not None
    return [WORKER, '--queue', str(queue), '--collection-command', sys.executable,
            '--collection-argument', str(COLLECTOR), '--collection-argument', '--config',
            '--collection-argument', str(settings), '--collection-timeout-seconds', '20']


def wait_for(root, count, timeout=20):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            if not (root / 'STATE.json').is_file():
                time.sleep(.05)
                continue
            folder, state = current_import(root)
            rows = [json.loads(line) for line in (folder / 'material.jsonl').read_text().splitlines()]
            if len(rows) == count: return rows, state
        except FileNotFoundError:
            pass
        time.sleep(.05)
    raise AssertionError(f'collection did not reach {count} records')


class Catalogue:
    """Writes only the owned test catalogue, using the actual Cozo C API."""
    def __init__(self, path):
        self.lib = ctypes.CDLL(COZO)
        self.lib.cozo_open_db.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.POINTER(ctypes.c_int32)]
        self.lib.cozo_open_db.restype = ctypes.c_void_p
        self.lib.cozo_run_query.argtypes = [ctypes.c_int32, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_bool]
        self.lib.cozo_run_query.restype = ctypes.c_void_p
        self.lib.cozo_free_str.argtypes = [ctypes.c_void_p]
        self.lib.cozo_close_db.argtypes = [ctypes.c_int32]
        self.handle = ctypes.c_int32()
        error = self.lib.cozo_open_db(b'sqlite', str(path).encode(), b'{}', ctypes.byref(self.handle))
        if error: raise RuntimeError(self.text(error))
        self.query(':create agent_resource {uri: String => name: String, purpose: String, scope: String, namespace_id: String, session_id: String, project_id: String, turn_id: String, sha256: String, expires_at: Int, source_provider: String, source_tool: String}')

    def text(self, pointer):
        if not pointer: raise RuntimeError('missing Cozo response')
        try: return ctypes.string_at(pointer).decode()
        finally: self.lib.cozo_free_str(pointer)

    def query(self, script, params=None):
        value = json.loads(self.text(self.lib.cozo_run_query(self.handle, script.encode(), json.dumps(params or {}).encode(), False)))
        if not value.get('ok'): raise RuntimeError(str(value))

    def add(self, root, identity, namespace):
        context = resource(root, identity + ':context', {'prompt': 'test context ' + identity}, namespace=namespace)
        relation = resource(root, identity, {'schema_version': 2, 'kind': 'flydelta_teaching_relation',
            'host_approved': True, 'status': 'resolved', 'positive_only': True,
            'conditioned_ref': context['uri'], 'teaching_key': 'fixture'}, namespace=namespace,
            purpose='flydelta_teaching_relation')
        fields = ['uri', 'name', 'purpose', 'scope', 'namespace_id', 'session_id', 'project_id', 'turn_id',
                  'sha256', 'expires_at', 'source_provider', 'source_tool']
        rows = []
        for descriptor in (context, relation):
            descriptor.update(name=descriptor['uri'], source_provider='flydelta', source_tool='test')
            rows.append([descriptor[name] for name in fields])
        names = ','.join(fields)
        self.query(f'?[{names}] <- $rows :put agent_resource {{{names}}}', {'rows': rows})

    def close(self):
        self.lib.cozo_close_db(self.handle)


@unittest.skipUnless(WORKER, 'explicit native worker required')
class NativeCollectionTests(unittest.TestCase):
    def test_disabled_collection_preserves_normal_worker(self):
        assert WORKER is not None
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            result = subprocess.run([WORKER, '--queue', str(root)], capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            self.assertIn(b'state=idle', result.stdout)
            self.assertFalse((root / 'collection.log').exists())

    def test_operator_argv_and_one_shot_restart(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            odd_path = root / 'config $(literal argument).json'; settings.rename(odd_path)
            for _ in range(2):
                result = subprocess.run(command(root / 'queue', odd_path), capture_output=True, timeout=25)
                self.assertEqual(result.returncode, 0, result.stderr.decode())
            rows, state = wait_for(root / 'collected', 1)
            self.assertEqual(len(state['versions']), 1)
            self.assertFalse(rows[0]['residual_training_ready'])

    def test_failed_collector_does_not_replace_material(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); bundle(root / 'source'); settings = config(root)
            subprocess.run(command(root / 'queue', settings), check=True, capture_output=True, timeout=25)
            before = (root / 'collected/STATE.json').read_bytes()
            (root / 'source/corpus.jsonl').write_text('{}\n')
            result = subprocess.run(command(root / 'queue', settings), capture_output=True, timeout=25)
            self.assertEqual(result.returncode, 1)
            self.assertEqual((root / 'collected/STATE.json').read_bytes(), before)
            self.assertLessEqual((root / 'queue/collection.log').stat().st_size, 65536)

    def test_native_worker_continues_into_learning_readiness_without_missing_data_training(self):
        try: import numpy
        except ImportError: self.skipTest('learning uses existing NumPy numerics')
        from test_learning_cycle import fixture
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);bundle(root/'source');settings=config(root)
            learner,learning,job,_,_=fixture(root)
            data=json.loads(job.read_text());data['config']['requirements']['require_natural']=True
            job.write_text(json.dumps(data))
            result=subprocess.run([*command(root/'queue',settings),'--collection-argument','--learning-config',
                '--collection-argument',str(learning)],capture_output=True,timeout=25)
            self.assertEqual(result.returncode,0,result.stderr.decode())
            state=json.loads((learner.store.root/'learning/STATE.json').read_text())
            self.assertEqual(next(iter(state['jobs'].values()))['status'],'blocked')
            self.assertEqual(learner.status()['current'],'v00000000')
            self.assertFalse(list((learner.store.root/'learning').glob('*/measurements')))

    def test_native_worker_builds_study_inputs_before_learning_tick(self):
        try: import numpy
        except ImportError: self.skipTest('learning uses existing NumPy numerics')
        from test_learning_cycle import fixture
        from test_study_inputs import settings as study_settings
        from test_material_qualification import IDENTITY,BINDING
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);bundle(root/'source');collection=config(root)
            learner,learning,_,_,_=fixture(root)
            cycle=json.loads(learning.read_text());cycle['jobs']=[];cycle['jobs_root']=str(root/'inputs');learning.write_text(json.dumps(cycle))
            study,_=study_settings(root)
            qualification=root/'qualification.json'
            qualification.write_text(json.dumps({'schema':'alc-qualification-config.v1','output_root':str(root/'qualified'),
                'model_identity':IDENTITY,'binding':BINDING}))
            arguments=[]
            for option,path in (('--qualification-config',qualification),('--study-inputs-config',study),('--learning-config',learning)):
                arguments.extend(['--collection-argument',option,'--collection-argument',str(path)])
            result=subprocess.run([*command(root/'queue',collection),*arguments],capture_output=True,timeout=25)
            self.assertEqual(result.returncode,0,result.stderr.decode())
            state=json.loads((root/'inputs/STATE.json').read_text());self.assertEqual(state['jobs'],[])
            report=json.loads(Path(state['current_report']).read_text());self.assertFalse(report['ready'])
            self.assertEqual(learner.status()['current'],'v00000000')
            self.assertFalse((learner.store.root/'learning/STATE.json').exists())

    def test_native_collection_continues_into_persisted_qualification(self):
        try: import numpy
        except ImportError: self.skipTest('qualification requires the existing NumPy numerics')
        from test_material_qualification import IDENTITY, BINDING
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);bundle(root/'source');settings=config(root)
            qualification=root/'qualification.json'
            qualification.write_text(json.dumps({'schema':'alc-qualification-config.v1','output_root':str(root/'qualified'),
                'model_identity':IDENTITY,'binding':BINDING}))
            result=subprocess.run([*command(root/'queue',settings), '--collection-argument','--qualification-config',
                '--collection-argument',str(qualification)],capture_output=True,timeout=25)
            self.assertEqual(result.returncode,0,result.stderr.decode())
            state=json.loads((root/'qualified/STATE.json').read_text())
            decisions=(root/'qualified'/state['current']/'decisions.jsonl').read_text().splitlines()
            self.assertEqual(len(decisions),1)
            row=json.loads(decisions[0]);self.assertEqual(row['route'],'positive')
            self.assertEqual(row['status'],'pending');self.assertFalse(row['training_ready'])

    def test_log_and_runtime_are_bounded(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name)
            assert WORKER is not None
            args = [WORKER, '--queue', str(root), '--collection-command', sys.executable,
                    '--collection-argument', '-c', '--collection-argument', "while True: print('x'*4096)",
                    '--collection-timeout-seconds', '1']
            result = subprocess.run(args, capture_output=True, timeout=6)
            self.assertEqual(result.returncode, 1)
            self.assertIn(b'runtime bound', result.stderr)
            self.assertLessEqual((root / 'collection.log').stat().st_size, 65536)

    @unittest.skipUnless(COZO, 'explicit Cozo library required')
    def test_watch_consumes_late_cross_namespace_resources_and_restarts(self):
        with tempfile.TemporaryDirectory() as name:
            root = Path(name); source = root / 'source'; source.mkdir()
            catalogue = Catalogue(source / 'resources.cozo')
            catalogue.add(source, 'first', 'namespace-one')
            settings = config(root, bundles=[], catalogues=[{'catalogue': str(source / 'resources.cozo'), 'blobs': str(source)}], cozo_library=COZO)
            with (root / 'worker.log').open('wb') as log:
                process = subprocess.Popen([*command(root / 'queue', settings), '--watch', '--poll-seconds', '1'], stdout=log, stderr=log)
                try:
                    _, first = wait_for(root / 'collected', 1)
                    catalogue.add(source, 'second', 'namespace-two')
                    rows, second = wait_for(root / 'collected', 2)
                    self.assertNotEqual(first['current'], second['current'])
                    self.assertEqual({row['scope']['namespace_id'] for row in rows}, {'namespace-one', 'namespace-two'})
                    self.assertTrue(all(not row['residual_training_ready'] for row in rows))
                    # A failed tick retains current data and watch mode keeps running.
                    original_config = settings.read_bytes()
                    settings.write_text('{}')
                    deadline = time.monotonic() + 5
                    while b'collection error:' not in (root / 'worker.log').read_bytes() and time.monotonic() < deadline:
                        time.sleep(.05)
                    self.assertIsNone(process.poll())
                    self.assertIn(b'collection error:', (root / 'worker.log').read_bytes())
                    self.assertEqual(current_import(root / 'collected')[1]['current'], second['current'])
                    settings.write_bytes(original_config)
                    catalogue.add(source, 'third', 'namespace-one')
                    rows, second = wait_for(root / 'collected', 3)
                    time.sleep(1.2)
                    self.assertEqual(current_import(root / 'collected')[1]['current'], second['current'])
                finally:
                    process.terminate(); process.wait(timeout=5)
            result = subprocess.run(command(root / 'queue', settings), capture_output=True, timeout=25)
            self.assertEqual(result.returncode, 0, result.stderr.decode())
            self.assertEqual(current_import(root / 'collected')[1]['current'], second['current'])
            catalogue.close()


if __name__ == '__main__':
    unittest.main()
