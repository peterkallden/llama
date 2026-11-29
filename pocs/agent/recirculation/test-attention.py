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
            compressed = folder/'trace.jsonl.gz'
            compressed.write_bytes(gzip.compress(trace.read_bytes()))
            compressed_output = folder/'compressed-report.json'
            subprocess.run([sys.executable,str(root / 'attention-analysis.py'),'report',str(compressed),str(compressed_output),
                            '--selection-file',str(choice)],check=True,capture_output=True)
            compressed_report = json.loads(compressed_output.read_text())
            self.assertEqual(report['trace_sha256'],compressed_report['trace_sha256'])
            self.assertEqual(report['summary'],compressed_report['summary'])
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

    def mechanism_fixture(self):
        prompt = 'old. action. entity?'
        metadata, inventories, records = {}, {}, []
        names = ['baseline','identity','control','recirculation','restore_k','restore_v','restore_both']
        margins = dict(zip(names,[1.,1.,.5,0.,-2.,1.,-3.]))
        for i in range(12):
            case_id = f'synthetic-{i}'
            metadata[case_id] = dict(old_state_text='old',update_text='action',question_text='entity?',entity_text='entity',
                                     operation=('retrieval','update','distractor')[i%3],language='en',template=0,family=i)
            inventories[case_id] = dict(prompt=prompt,token_byte_lengths=[1]*len(prompt),token_ids=list(range(len(prompt))))
            arms = []
            for name in names:
                probabilities = [.2,.1,.1] if name in ('baseline','identity','control') else [.25,.15,.1]
                if name in ('restore_k','restore_both'): probabilities = [.3,.12,.1]
                heads = [dict(query_head=h,kv_head=h//2,entropy=1.,entries=[dict(position=p,probability=v) for p,v in zip((2,10,18),probabilities)],
                              top=[dict(position=0,probability=.1),dict(position=1,probability=.1)]) for h in range(16)]
                arms.append(dict(arm=name,margin=margins[name],expected_logprobs=[margins[name]],incorrect_logprobs=[0.],
                                 attention=[dict(layer=16,query_position=18,heads=heads)]))
            records.append(dict(case_id=case_id,source=7,destination=2,anchor='write',position=10,
                                old_position=2,write_position=10,read_position=18,entity_position=18,question_start=13,arms=arms))
        return records,metadata,inventories

    def test_mechanism_signs_and_missing_masks(self):
        records,metadata,inventories = self.mechanism_fixture()
        cases,heads = a.mechanism_cases(records,metadata,inventories)
        self.assertEqual(len(cases),12)
        self.assertEqual(len(heads),192)
        c = cases[0]
        self.assertEqual((c['G'],c['E_K'],c['E_V'],c['E_KV'],c['J']),(-1.,2.,-1.,3.,2.))
        self.assertEqual(c['outcome_group'],'worsened')
        self.assertFalse(c['eliminates_positive_gain']['restore_k'])
        self.assertFalse(c['coverage']['old_binding']['full_mask_available'])
        self.assertEqual(c['coverage']['old_binding']['available_tokens'],[2])
        self.assertEqual(c['v_restoration_focus_max_difference'],0.)
        self.assertIsNone(c['target_update_endpoint'])
        self.assertEqual(cases[1]['target_update_endpoint'],10)
        self.assertEqual(cases[2]['distractor_update_endpoint'],10)
        groups = a.mechanism_groups(cases)
        self.assertEqual(groups['improved']['n'],0)
        self.assertIsNone(groups['all']['associations']['G_vs_E_K']['pearson'])
        for arm in records[0]['arms']:
            if arm['arm'] == 'restore_k': arm['attention'][0]['heads'][0]['entries'].pop(0)
        with self.assertRaises(ValueError): a.mechanism_cases(records,metadata,inventories)

    def test_mechanism_rejects_mismatched_experiments(self):
        records,metadata,inventories = self.mechanism_fixture()
        records[0]['arms'].pop()
        with self.assertRaises(ValueError): a.mechanism_cases(records,metadata,inventories)
        records,metadata,inventories = self.mechanism_fixture()
        records[0]['arms'][4]['attention'][0]['query_position'] = 19
        with self.assertRaises(ValueError): a.mechanism_cases(records,metadata,inventories)
        records,metadata,inventories = self.mechanism_fixture()
        records[0]['read_position'] = 13
        with self.assertRaises(ValueError): a.mechanism_cases(records,metadata,inventories)

    def test_mechanism_algebra_and_utf8(self):
        positive = a.mechanism_effects(dict(baseline=0.,recirculation=2.,restore_k=1.,restore_v=3.,restore_both=0.))
        self.assertEqual(positive,dict(G=2.,E_K=1.,E_V=-1.,E_KV=2.,J=2.))
        negative = a.mechanism_effects(dict(baseline=0.,recirculation=2.,restore_k=1.,restore_v=1.,restore_both=3.))
        self.assertEqual(negative['J'],-3.)
        with self.assertRaises(ValueError):
            a.mechanism_effects(dict(baseline=0.,recirculation=float('nan'),restore_k=1.,restore_v=1.,restore_both=3.))
        prompt = '\u00c5. update. Q'
        inv = dict(prompt=prompt,token_byte_lengths=[2]+[1]*(len(prompt)-1),token_ids=list(range(len(prompt))))
        self.assertEqual(a.span_tokens(inv,'\u00c5'),[0])
        self.assertEqual(a.span_tokens(inv,'Q',within='update. Q'),[len(prompt)-1])
        self.assertIsNone(a.association([1.,1.,1.],[2.,3.,4.])['pearson'])
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)/'trace.jsonl.gz'
            raw = b'{"event":"attention_study","test":1}\n'
            path.write_bytes(gzip.compress(raw))
            self.assertEqual(a.trace_bytes(path),raw)
            self.assertEqual(a.rows(path),[dict(event='attention_study',test=1)])

    def test_mechanism_provenance_rejection(self):
        import argparse
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            trace = folder/'trace.jsonl.gz'
            trace.write_bytes(gzip.compress(b'{"event":"configuration"}\n'))
            reference = folder/'reference.json'
            reference.write_text(json.dumps(dict(trace_sha256='wrong')))
            choice = folder/'selection.json'
            choice.write_text(json.dumps(dict(holdout_used=False,read_anchor='entity')))
            output = folder/'output.json'
            args = argparse.Namespace(trace=str(trace),reference_report=str(reference),selection_file=str(choice),output=str(output))
            with self.assertRaisesRegex(ValueError,'identities differ'): a.mechanism_report(args)
            self.assertFalse(output.exists())


if __name__ == '__main__': unittest.main()
