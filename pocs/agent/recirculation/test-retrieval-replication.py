"""Model-free contracts for the fixed independent replication."""
import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
root=Path(__file__).parent
spec=importlib.util.spec_from_file_location('replication',root/'retrieval-replication.py')
r=importlib.util.module_from_spec(spec);spec.loader.exec_module(r)

class Contracts(unittest.TestCase):
    def test_balance_and_matching(self):
        data=r.dataset()[:-1]
        self.assertEqual(len(data),36)
        self.assertEqual(len({d['scenario'] for d in data}),12)
        for scenario in {d['scenario'] for d in data}:
            group=[d for d in data if d['scenario']==scenario]
            self.assertEqual({d['operation'] for d in group},{'retrieval','update','distractor'})
            self.assertEqual(len({d['user'].replace(d['update_text'],'<ACTION>') for d in group}),1)
        for language in ('en','sv'):
            for template in range(3):
                self.assertEqual(sum(d['language']==language and d['template']==template and d['operation']=='retrieval' for d in data),2)
        previous=[]
        for split in ('development','evaluation'):
            previous += [json.loads(s) for s in (root/'data'/f'attention-{split}.jsonl').read_text().splitlines()]
        self.assertFalse({d['id'] for d in data}&{d['id'] for d in previous})
        self.assertFalse({d['entity_text'] for d in data}&{d.get('entity_text') for d in previous})

    def test_zero_boundaries(self):
        e=r.EPSILON
        self.assertEqual(r.signs(e,e),('near_zero_axis','00'))
        self.assertEqual(r.signs(-e,-e),('near_zero_axis','00'))
        self.assertEqual(r.signs(2*e,2*e),('both_positive','++'))
        self.assertEqual(r.signs(2*e,-2*e),('improved_without_positive_K','+-'))
        self.assertEqual(r.signs(-2*e,2*e),('positive_K_without_improvement','-+'))
        self.assertEqual(r.signs(-2*e,-2*e),('neither_positive','--'))

    def test_triplet_bootstrap(self):
        cases=[]
        for scenario,value in [('a',1.),('b',2.),('c',4.)]:
            for op,offset in [('retrieval',0),('update',10),('distractor',20)]:
                cases.append(dict(scenario=scenario,operation=op,G=value+offset,E_K=value+offset,G_K=value+offset,J=value+offset))
        result=r.bootstrap(cases,draws=100,seed=7)
        self.assertEqual(result,r.bootstrap(cases,draws=100,seed=7))
        for i in (0,1):self.assertAlmostEqual(result['update']['G'][i]-result['retrieval']['G'][i],10.)
        with self.assertRaises(ValueError):r.bootstrap(cases[:-1],draws=100,seed=7)

    def test_seal_and_tampering(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)/'batch'
            r.prepare(folder)
            manifest,items=r.verify(folder/'manifest.json')
            self.assertEqual(len(items),36)
            self.assertEqual(manifest['epsilon'],.0001)
            with self.assertRaises(ValueError):r.prepare(folder)
            with (folder/'cases.jsonl').open('a') as stream:stream.write('\n')
            with self.assertRaisesRegex(ValueError,'hash mismatch'):r.verify(folder/'manifest.json')

    def test_complete_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)/'batch'
            r.prepare(folder)
            manifest,items=r.verify(folder/'manifest.json')
            events=[dict(event='configuration',experiment_mode='attention-replication',backend='CPU',threads=1,beta=1,extra_passes=1,alpha=.03)]
            for item in items:
                prompt=item['system']+'\n'+item['user']+'\nAssistant:\n'
                inventory=dict(event='attention_tokens',case_id=item['id'],prompt=prompt,
                               token_ids=list(range(len(prompt.encode('utf-8')))),token_byte_lengths=[1]*len(prompt.encode('utf-8')))
                old=r.a.span_tokens(inventory,item['old_state_text'])[-1]
                write=r.a.span_tokens(inventory,item['update_text'])[-1]
                question=r.a.span_tokens(inventory,item['question_text'])[0]
                entity=r.a.span_tokens(inventory,item['entity_text'],within=item['question_text'])[-1]
                events.append(inventory)
                arms=[]
                for name,margin in zip(r.ARMS,[0.,0.,.25,2.,1.,2.5,.5]):
                    heads=[dict(query_head=h,kv_head=h//2,entropy=1.,top=[],entries=[dict(position=p,probability=v) for p,v in ((old,.1),(write,.2),(entity,.1))]) for h in range(16)]
                    arms.append(dict(arm=name,margin=margin,expected_logprobs=[margin],incorrect_logprobs=[0.],
                                     attention=[dict(layer=16,query_position=entity,pass_name='A',heads=heads)]))
                events.append(dict(event='attention_study',phase='evaluate',case_id=item['id'],source=7,destination=2,anchor='write',
                    position=write,old_position=old,write_position=write,question_start=question,entity_position=entity,read_position=entity,
                    flash_attention=False,observation_checked=True,identity_checked=True,norm_matched=True,arms=arms))
            trace=Path(tmp)/'trace.jsonl'
            trace.write_text(''.join(json.dumps(e)+'\n' for e in events))
            output=Path(tmp)/'report.json'
            r.report(trace,folder/'manifest.json',output)
            report=json.loads(output.read_text())
            self.assertTrue(report['joint_pattern_supported'])
            self.assertEqual(report['groups']['retrieval']['quadrants']['both_positive'],12)
            self.assertEqual(report['groups']['retrieval']['metrics']['G_K']['mean'],1.)
            self.assertEqual(report['heads'],576)
            self.assertEqual(report['primary']['G']['bootstrap_95'],[2.,2.])
            self.assertTrue(output.with_suffix('.md').exists())
            self.assertTrue(output.with_suffix('.heads.csv').exists())

if __name__=='__main__':unittest.main()
