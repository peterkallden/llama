"""Actual C++ producer -> resource import -> qualification -> study assessment."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from artifacts.learning_material import resource_record
from artifacts.provenance import digest,write
from runtime.material_sources import ResourceReader
from runtime.qualification_session import run
from runtime.study_inputs import build
from test_learning_material import resource
from test_qualification_session import fixture
from test_study_inputs import settings

PRODUCER=os.environ.get('ALC_SOURCE_PRODUCER')


@unittest.skipUnless(PRODUCER,'explicit native source producer required')
class NativeLearningSourceTests(unittest.TestCase):
    def test_cpp_source_keeps_exact_contract_origin_and_held_out_partition(self):
        assert PRODUCER is not None
        with tempfile.TemporaryDirectory() as name:
            root=Path(name);exported=root/'native.json'
            subprocess.run([PRODUCER],env={**os.environ,'ALC_NATIVE_SOURCE_EXPORT':str(exported)},check=True,capture_output=True,timeout=30)
            values=json.loads(exported.read_text());descriptors=[]
            for uri,payload in values.items():
                purpose='flydelta_teaching_relation' if payload.get('kind')=='flydelta_teaching_relation' else 'context'
                descriptors.append(resource(root,uri,payload,namespace='consumer-namespace',purpose=purpose))
            relation=next(d for d in descriptors if d['purpose']=='flydelta_teaching_relation')
            row=resource_record('native-producer',relation,ResourceReader(descriptors,root))
            self.assertTrue(row['available_for_study'],row['issues'])
            self.assertEqual(row['split'],'evaluation');self.assertEqual(row['source_class'],'controlled_experiment')
            self.assertEqual(row['contexts']['conditioned']['payload']['messages'][0]['content'],'Exact post-presentation context')
            self.assertEqual(row['contexts']['conditioned']['payload']['tool_output_format'],'dsl')
            imported,qualification=fixture(root,[row])
            result=run(imported,qualification)
            decisions=[json.loads(line) for line in (Path(result['current'])/'decisions.jsonl').read_text().splitlines()]
            self.assertEqual(decisions[0]['route'],'positive');self.assertEqual(decisions[0]['status'],'pending')
            self.assertEqual(decisions[0]['source_class'],'controlled_experiment');self.assertEqual(decisions[0]['producer_split'],'evaluation')
            config,_=settings(root);assessment=build(result['current'],config)
            self.assertFalse(assessment['ready']);self.assertIsNone(assessment['job'])
            self.assertFalse(list((root/'inputs').glob('job-*')))


if __name__=='__main__':unittest.main()
