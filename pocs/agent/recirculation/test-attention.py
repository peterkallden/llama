"""Data balance and selection leakage contracts, independent of model execution."""
import importlib.util
import json
import gzip
import subprocess
import sys
import tempfile
from pathlib import Path
import unittest
root = Path(__file__).parent
spec = importlib.util.spec_from_file_location('analysis', root / 'attention-analysis.py')
a = importlib.util.module_from_spec(spec)
spec.loader.exec_module(a)

class Contracts(unittest.TestCase):
    def test_design(self):
        ids = []
        for split in ('development', 'evaluation'):
            rows = [json.loads(s) for s in (root / 'data' / f'attention-{split}.jsonl').read_text().splitlines()][:-1]
            self.assertEqual(len(rows), 12)
            ids.append({r['id'] for r in rows})
            for family in (0, 1):
                for template in (0, 1):
                    self.assertEqual({r['operation'] for r in rows if r['family']==family and r['template']==template}, {'retrieval','update','distractor'})
            for template in (0, 1):
                self.assertEqual({r['language'] for r in rows if r['template']==template}, {'en','sv'})
        self.assertFalse(ids[0] & ids[1])
    def test_matrix_completeness(self):
        records = []
        case_ids = json.loads((root / 'data/attention-manifest.json').read_text())['splits']['evaluation']['cases']
        for case_id in case_ids:
            for source,destination in ((7,2),(11,4)):
                for anchor in ('write','read','late'):
                    names = ['baseline','identity','control','recirculation']
                    if anchor == 'write': names += ['restore_k','restore_v','restore_both']
                    records.append(dict(event='attention_study',case_id=case_id,source=source,destination=destination,anchor=anchor,
                        phase='evaluate',flash_attention=False,observation_checked=True,identity_checked=True,
                        norm_matched=True,wall_us=1,old_position=0,write_position=1,read_position=3,entity_position=3,question_start=2,
                        arms=[dict(arm=n,margin=0.,attention=[dict(query_position=3,heads=[dict(query_head=h,kv_head=h//2,entropy=0.,entries=[dict(position=0,probability=.5),dict(position=1,probability=.5)]) for h in range(16)])]) for n in names]))
        report = a.summarize(records)
        self.assertEqual(len(report['summary']),6)
        self.assertEqual(report['paired_timing']['7->2/read-minus-write']['mean'],0.)
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            trace = folder / 'trace.jsonl'
            trace.write_text(''.join(json.dumps(r)+'\n' for r in records))
            choice = folder / 'selection.json'
            choice.write_text(json.dumps(dict(holdout_used=False,read_anchor='entity')))
            output = folder / 'report.json'
            subprocess.run([sys.executable,str(root / 'attention-analysis.py'),'report',str(trace),str(output),
                            '--selection-file',str(choice)],check=True,capture_output=True)
            report = json.loads(output.read_text())
            self.assertEqual(report['case_table']['rows'],72)
            self.assertEqual(report['attention_table']['rows'],5760)
            with gzip.open(folder / report['attention_table']['file'],'rt') as stream:
                self.assertEqual(sum(1 for _ in stream),5761)
            self.assertTrue(output.with_suffix('.md').exists())
        with self.assertRaises(ValueError): a.summarize(records[:-1])
        records[-1] = records[0]
        with self.assertRaises(ValueError): a.summarize(records)

    def test_selection_ignores_outcomes(self):
        rows = [dict(case_id=str(i),source=7,destination=2,anchor='write',phase='observe',observation_checked=True,flash_attention=False,
                     old_position=0,write_position=1,entity_position=3,question_start=2,arms=[dict(arm='baseline',margin=999,attention=[
                         dict(query_position=p,heads=[dict(query_head=h,kv_head=h//2,entropy=0.,entries=[dict(position=0,probability=v)]+([dict(position=3,probability=1-v)] if p==3 else [])) for h in range(16)]) for p,v in ((2,.1),(3,.2))])]) for i in range(12)]
        first = a.select(rows)
        for r in rows: r['arms'][0]['margin']=-999
        self.assertEqual(first,a.select(rows))
        self.assertEqual(first['read_anchor'],'entity')
        with self.assertRaises(ValueError): a.select(rows + rows[:1])
        with self.assertRaises(ValueError): a.summarize([])

if __name__ == '__main__': unittest.main()
