"""Oracle maxima are not policies: keep budgets, A/B direction and abstentions."""
import copy
import gzip
import importlib.util
import json
import re
import tempfile
import unittest
from pathlib import Path
ROOT=Path(__file__).parent
spec=importlib.util.spec_from_file_location('oracle',ROOT/'oracle-opportunity.py')
o=importlib.util.module_from_spec(spec);spec.loader.exec_module(o)

class Contracts(unittest.TestCase):
    def test_choice_and_negative_transfer(self):
        self.assertIsNone(o.choose([0.,-1.,o.EPSILON,-2.]))
        self.assertEqual(o.choose([.1,.1,0.,0.]),0)
        with self.assertRaises(ValueError):o.choose([1.,2.,3.])
        with self.assertRaises(ValueError):o.choose([1.,2.,3.,float('nan')])
        v=o.pair_effects([.1,0.,0.,0.],[0.,.05,0.,0.],[-.2,.7,0.,0.],[.1,-.15,0.,0.])
        self.assertEqual(v['choice_R_A'],0)
        self.assertEqual(v['choice_R_B'],1)
        self.assertEqual(v['transfer_R'],-.2)
        self.assertEqual(v['transfer_control'],-.15)
        self.assertAlmostEqual(v['oracle_R'],.4)
        self.assertAlmostEqual(v['oracle_control'],.075)
        self.assertAlmostEqual(v['transfer_gap'],-.05)
        null=o.pair_effects([0.]*4,[.1,0.,0.,0.],[0.]*4,[.1,0.,0.,0.])
        self.assertEqual(null['oracle_R'],0.)
        self.assertLess(null['oracle_gap'],0.)
        self.assertEqual(null['transfer_R'],0.)
        self.assertFalse(null['selected_R_A'])

    def test_dataset_and_seal(self):
        data=o.dataset()[:-1]
        self.assertEqual(len(data),144)
        self.assertEqual(len({r['scenario'] for r in data}),24)
        self.assertEqual(len({r['unit'] for r in data}),72)
        old=[]
        for split in ('development','evaluation'):
            old += [json.loads(s) for s in (ROOT/'data'/f'attention-{split}.jsonl').read_text().splitlines()]
        old += [json.loads(s) for s in (ROOT/'results/retrieval-replication-qwen3/frozen/cases.jsonl').read_text().splitlines()]
        quoted=lambda rows:{name for row in rows for name in re.findall(r'"([^"]+)"',row['user'])}
        self.assertFalse(quoted(data)&quoted(old))
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)/'batch';o.prepare(folder)
            m,items=o.verify(folder/'manifest.json')
            self.assertEqual(m['expected_cells'],576)
            self.assertEqual(m['expected_scored_arms'],2304)
            with self.assertRaises(ValueError):o.prepare(folder)
            with (folder/'cases.jsonl').open('a') as stream:stream.write('\n')
            with self.assertRaisesRegex(ValueError,'hash mismatch'):o.verify(folder/'manifest.json')

    def fixture(self):
        items=o.dataset(smoke=True)[:-1]
        events=[dict(event='configuration',experiment_mode='oracle-opportunity',backend='CPU',threads=1,beta=1,extra_passes=1,alpha=.03)]
        for item in items:
            prompt=item['system']+'\n'+item['user']+'\nAssistant:\n'
            inventory=dict(event='attention_tokens',case_id=item['id'],prompt=prompt,token_byte_lengths=[1]*len(prompt.encode()),token_ids=list(range(len(prompt.encode()))))
            old=o.a.span_tokens(inventory,item['old_state_text'])[-1]
            write=o.a.span_tokens(inventory,item['update_text'])[-1]
            read=o.a.span_tokens(inventory,item['entity_text'],within=item['question_text'])[-1]
            events.append(inventory)
            gains=[.1,0.,0.,0.] if item['form']=='A' else [-.2,.7,0.,0.]
            controls=[0.,.05,0.,0.] if item['form']=='A' else [.1,-.15,0.,0.]
            for i,(source,destination,anchor) in enumerate(o.CANDIDATES):
                arms=[]
                for name,margin in zip(o.ARMS,[0.,0.,controls[i],gains[i]]):
                    heads=[dict(query_head=h,kv_head=h//2,entropy=1.,entries=[dict(position=p,probability=v) for p,v in ((old,.1),(write,.2),(read,.1))]) for h in range(16)]
                    arms.append(dict(arm=name,margin=margin,expected_logprobs=[margin],incorrect_logprobs=[0.],patch_norm=0. if name in ('baseline','identity') else 1.,
                                     attention=[dict(layer=16,query_position=read,heads=heads)]))
                events.append(dict(event='attention_study',phase='evaluate',case_id=item['id'],source=source,destination=destination,anchor=anchor,position=write if anchor=='write' else read,
                    old_position=old,write_position=write,read_position=read,entity_position=read,flash_attention=False,observation_checked=True,identity_checked=True,norm_matched=True,arms=arms,wall_us=1))
        return events,items

    def test_grid_and_common_baseline(self):
        events,items=self.fixture()
        cells,gates=o.decode_cells(events,items)
        self.assertEqual(len(cells),2)
        self.assertEqual(gates['max_baseline_token_difference'],0.)
        broken=copy.deepcopy(events);broken[-1]=copy.deepcopy(broken[-2])
        with self.assertRaises(ValueError):o.decode_cells(broken,items)
        with self.assertRaises(ValueError):o.decode_cells(events[:-1],items)
        broken=copy.deepcopy(events)
        cell=next(e for e in broken if e['event']=='attention_study' and e['anchor']=='read')
        cell['arms'][0]['margin']=.05;cell['arms'][0]['expected_logprobs']=[.05]
        with self.assertRaisesRegex(ValueError,'baseline'):o.decode_cells(broken,items)
        broken=copy.deepcopy(events)
        next(e for e in broken if e['event']=='attention_study')['arms'].pop()
        with self.assertRaisesRegex(ValueError,'budget'):o.decode_cells(broken,items)
        broken=copy.deepcopy(events)
        next(e for e in broken if e['event']=='attention_study')['arms'][2]['patch_norm']=2.
        with self.assertRaisesRegex(ValueError,'norm mismatch'):o.decode_cells(broken,items)

    def test_complete_streamed_report(self):
        events,items=self.fixture()
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)/'batch';o.prepare(folder,smoke=True)
            trace=Path(tmp)/'trace.jsonl.gz'
            raw=''.join(json.dumps(e)+'\n' for e in events).encode()
            trace.write_bytes(gzip.compress(raw))
            output=Path(tmp)/'report.json';o.report(trace,folder/'manifest.json',output)
            r=json.loads(output.read_text())
            self.assertEqual(r['purpose'],'mechanical_smoke')
            self.assertEqual(r['cost']['cells'],8)
            self.assertEqual(r['cost']['scored_arms'],32)
            self.assertEqual(r['pairs'][0]['transfer_R'],-.2)
            self.assertEqual(r['groups']['all']['selected_R_B_negative'],1)
            self.assertAlmostEqual(r['groups']['all']['metrics']['oracle_control']['mean'],.075)
            self.assertTrue(output.with_suffix('.cases.csv').exists())
            self.assertTrue(output.with_suffix('.pairs.csv').exists())
            self.assertTrue(output.with_suffix('.md').exists())

    def test_cluster_bootstrap_unit(self):
        rows=[]
        for s in range(3):
            for op,offset in [('retrieval',0.),('update',10.)]:
                value=float(s)+offset
                rows.append(dict(scenario=str(s),operation=op,oracle_R=value,oracle_control=value,oracle_gap=value,
                    transfer_R=value,transfer_control=value,transfer_gap=value,fixed_R=[value]*4,fixed_control=[value]*4,
                    selected_R_A=True,selected_control_A=True))
        groups=o.group_statistics(rows,100,7,.02)
        for i in (0,1):self.assertAlmostEqual(groups['update']['metrics']['oracle_R']['bootstrap_95'][i]-groups['retrieval']['metrics']['oracle_R']['bootstrap_95'][i],10.)

if __name__=='__main__':unittest.main()
