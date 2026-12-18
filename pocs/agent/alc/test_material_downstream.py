"""Coverage and reference integrity of unlabeled frozen downstream evaluation."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
from evaluation.material_downstream import summarize_material


class MaterialDownstreamTests(unittest.TestCase):
    def fixture(self):
        rows = [{'kind':'manifest'}]
        for kind in ('replay_check','checkpoint_check'): rows.append({'kind':kind,'scenario':'s','logit_max_abs':0})
        rows.append({'kind':'reference_logits','scenario':'s','values':[1.,2.]})
        for arm in ('identity','before','after'):
            for step in range(4):
                rows.append({'kind':'comparison','scenario':'s','split':'evaluation','arm':arm,'step':step,
                    'kl_reference_to_candidate':0.,'logit_rmse':0.,'logit_max_abs':0.,'top1_agreement':True,'top10_overlap':1.})
        for arm in ('original','identity','before','after'):
            rows.append({'kind':'response','scenario':'s','split':'evaluation','arm':arm,'tokens':[1,2],'text':'reply','stop':'eog'})
        rows.append({'kind':'completion','scenarios':1,'elapsed_seconds':1.})
        return rows

    def check(self,rows):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name)/'results.jsonl'; path.write_text(''.join(json.dumps(r)+'\n' for r in rows))
            return summarize_material(path,[{'scenario':'s','split':'evaluation'}],{'s':[1.,2.]},['identity','before','after'],3)

    def test_complete_unlabeled_coverage_and_response_preservation(self):
        result = self.check(self.fixture())
        self.assertTrue(result['cached_original_logits_identical'])
        self.assertEqual(result['cohorts']['evaluation']['after']['responses_identical_to_original'],1)

    def test_missing_duplicate_and_changed_partition_rejected(self):
        original = self.fixture()
        for rows,reason in ((original[:-2]+original[-1:],'response coverage'),
                (original[:2]+original[1:],'duplicate'),
                ([{**r,'split':'train'} if r['kind']=='comparison' else r for r in original],'partition')):
            with self.assertRaisesRegex(ValueError,reason): self.check(rows)

    def test_cached_logits_and_identity_controls_must_be_exact(self):
        for kind,field,value,reason in (('reference_logits','values',[1.,2.001],'cached original'),
                ('replay_check','logit_max_abs',.001,'reference replay'),
                ('checkpoint_check','logit_max_abs',.001,'reference replay'),
                ('response','tokens',[2,1],'identity response'),
                ('comparison','logit_max_abs',.001,'identity trajectory')):
            rows = copy.deepcopy(self.fixture())
            row = next(r for r in rows if r['kind']==kind and ('arm' not in r or r['arm']=='identity'))
            row[field] = value
            with self.assertRaisesRegex(ValueError,reason): self.check(rows)

    def test_unknown_and_after_completion_rejected(self):
        rows = self.fixture()
        with self.assertRaisesRegex(ValueError,'after completion'): self.check(rows+[rows[1]])
        rows[1]['kind']='sensitivity_metric'
        with self.assertRaisesRegex(ValueError,'unexpected'): self.check(rows)

    def test_dsl_parser_receipts_have_explicit_denominators(self):
        rows = self.fixture()
        for row in rows:
            if row['kind']=='response':
                row.update(tool_parse_valid=True,tool_parse_error='',tool_call={'name':'example','arguments':{}})
        result = self.check(rows)
        self.assertEqual(result['cohorts']['evaluation']['after']['dsl_parser']['checked'],1)
        self.assertEqual(result['cohorts']['evaluation']['after']['dsl_parser']['valid'],1)
        next(row for row in rows if row['kind']=='response')['tool_parse_valid']='yes'
        with self.assertRaisesRegex(ValueError,'invalid DSL parser receipt'):self.check(rows)
