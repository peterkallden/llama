"""Bind repair-stream orchestration to the existing native continuation engine."""
import copy
from pathlib import Path
import numpy as np
from artifacts.captures import read_reference_capture
from artifacts.predictors import export_model,predict,load_predictor
from artifacts.provenance import verify_bindings,write
from contract_learning import logits,native


class NativeStreamEvaluator:
    """The host verifier supplies semantic receipts; text equality is not quality.

    Callers bind the source protocol, case inputs and verification contracts before
    constructing this adapter. Unsupported verification must return known=False.
    No request-boundary daemon connection or independent inference runtime exists.
    """
    def __init__(self,root,protocol,capture,verify):
        self.root=Path(root);self.protocol=protocol;self.verify=verify;self.counter=0
        verify_bindings(protocol.get('input_bindings',{}))
        verify_bindings({protocol['model']:protocol['model_sha256'],protocol['functional']:protocol['functional_sha256']})
        self.retention_reference=load_predictor(protocol['parent_artifact'])
        self.reference=read_reference_capture(Path(capture),protocol['binding']['layer'],protocol['model_sha256'],fresh=True)
        self.cached=logits(Path(capture)/'observed.jsonl')

    def __call__(self,models,subjects,phase):
        if phase not in ('calibration','evaluation','training_diagnostic') or not models or not subjects or {'identity','retention_reference'} & set(models):raise ValueError('invalid native stream evaluation')
        expected_splits=('calibration','retention') if phase=='calibration' else (('train',) if phase=='training_diagnostic' else ('evaluation',))
        if any(s['split'] not in expected_splits for s in subjects):raise ValueError('native evaluation phase leakage')
        # The existing native probe budget is twelve arms, including two controls.
        if len(models)>10:
            items=list(models.items());result={}
            for start in range(0,len(items),10):result.update(self(dict(items[start:start+10]),subjects,phase))
            return result
        self.counter+=1;folder=self.root/f'{phase}-{self.counter}';folder.mkdir(parents=True,exist_ok=False)
        cases=[copy.deepcopy(s['case']) for s in subjects]
        if len({c['scenario'] for c in cases})!=len(cases):raise ValueError('duplicate native evaluation input')
        replacements={}
        artifacts={}
        for index,(name,model) in enumerate(models.items()):
            child=folder/f'model-{index}';child.mkdir();artifacts[name]=export_model(child,'parameters',model)[0]
        for case in cases:
            scenario=case['scenario'];before=np.asarray(self.reference.records[scenario]['row']['before'],np.float32)
            replacements[scenario]={name:before+predict(model,before) for name,model in models.items()}
        child=folder/'retention-reference';child.mkdir();artifacts['retention_reference']=export_model(child,'parameters',self.retention_reference)[0]
        for case in cases:
            scenario=case['scenario'];before=np.asarray(self.reference.records[scenario]['row']['before'],np.float32)
            replacements[scenario]['retention_reference']=before+predict(self.retention_reference,before)
        write(folder/'candidate-lock.json',artifacts)
        report=native(self.root,folder/'execution',self.protocol,self.protocol['capture_parent'],self.reference,cases,
            replacements,cached={s:self.cached[s] for s in replacements},arm_names=['identity','retention_reference',*models])
        baseline=self.verify(folder,report,'retention_reference',subjects)
        result={}
        for name in models:
            verdicts=self.verify(folder,report,name,subjects);rows=[]
            for subject,case in zip(subjects,cases):
                scenario=case['scenario'];value=verdicts[scenario];old=baseline[scenario]
                rows.append({'case_id':subject['id'],'split':subject['split'],
                    'cohort':'retention' if subject['split']=='retention' else 'repair',
                    'known':value['known'],'passed':value['passed'],'reference_known':old['known'],'reference_passed':old['passed'],
                    'parser_checked':value['parser_checked'],'parser_valid':value['parser_valid'],
                    'format_applicable':value['format_applicable'],'measurement_kind':'observed_behavior'})
            for subject,row in zip(subjects,rows):
                comparisons=[c for c in report.get('comparisons',[]) if c['scenario']==subject['case']['scenario'] and c['arm']==name]
                endpoint=[c for c in comparisons if c.get('step')==0]
                if len(endpoint)==1:
                    row['functional_metrics']={k:endpoint[0][k] for k in ('logit_max_abs','logit_rmse','kl_reference_to_candidate')}
            result[name]=rows
        write(folder/'behavioral-receipts.json',result)
        return result


def dataset_oracle_verifier(protocol):
    """Reuse the registered native verifier; unsupported contracts stay unknown.

    The historical factory name remains compatible with existing callers.
    Workflow and grounded-answer contracts are verified by the same C++ bridge.
    """
    from repair_state_learning import scores
    supported=copy.deepcopy(protocol)
    def supported_contract(spec):
        kind=spec.get('semantic_kind')
        if kind in ('dataset','dataset_operation'):return 'expected_decision' in spec
        return kind in ('workflow_checks','workflow_result_requirement','grounded_answer')
    supported['links']=[link for link in protocol['links'] if supported_contract(link['verifier'])]
    covered={s for link in supported['links'] for s in link['roles'].values()}
    def verify(folder,report,arm,subjects):
        requested={s['case']['scenario'] for s in subjects}
        verdicts=scores(folder,supported,report,arm,'oracle-'+arm.replace('/','_'),timeout=protocol.get('timeout_seconds')) if covered & requested else {}
        responses={(r['scenario'],r['arm']):r for r in report['responses']}
        result={}
        for subject in subjects:
            scenario=subject['case']['scenario'];row=verdicts.get(scenario);response=responses[scenario,arm]
            chat=subject['case']['chat']
            applicable=subject.get('format_applicable',bool(chat.get('tools') or chat.get('model_tools')))
            result[scenario]={'known':False if row is None else row['oracle_known'],
                'passed':False if row is None else row['intent_fields_match'] and row['stop']=='eog',
                'parser_checked':'tool_parse_valid' in response or row is not None and 'parser_valid' in row,
                'parser_valid':row.get('parser_valid',False) if row is not None else response.get('tool_parse_valid',False),
                'format_applicable':applicable}
        return result
    return verify
