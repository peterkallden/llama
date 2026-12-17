"""Measured representation tradeoffs; task/model knowledge stays outside pareto.py."""
import argparse
import json
import math
from pathlib import Path
from statistics import mean
import numpy as np
from artifacts.provenance import digest
from evaluation.native_records import summarize
from pareto import Candidate, Objective, Policy, analyze, policy_from_dict, policy_to_dict

DEFAULT_OBJECTIVES = (Objective('endpoint_kl'), Objective('continuation_kl'))


from artifacts.predictors import verify_artifact
from evaluation.representations import evaluate_batches


def register_policy(root, path):
    if path is None: return None
    policy = policy_to_dict(policy_from_dict(json.loads(Path(path).read_text())))
    target = root/'selection-policy.json'
    target.write_text(json.dumps(policy,indent=2,allow_nan=False)+'\n')
    return {'policy':policy,'sha256':digest(target),'file':target.name}


def registered_policy(root, binding):
    if binding is None: return None
    path = root/binding['file']
    if digest(path) != binding['sha256'] or json.loads(path.read_text()) != binding['policy']:
        raise ValueError('registered selection policy changed')
    return policy_from_dict(binding['policy'])


def probe_geometric(path, arms):
    result={name:[] for name in arms}
    with path.open() as stream:
        next(stream)
        for line in stream:
            row=json.loads(line)
            reference=np.asarray(row['reference_after'],dtype=np.float32).astype(float)
            if reference.ndim!=1 or not reference.size or not np.isfinite(reference).all():raise ValueError('invalid reference state')
            selected={arm['name']:arm for arm in row['arms'] if arm['name'] in result}
            if set(selected)!=set(result):raise ValueError('incomplete measured replacement states')
            for name,arm in selected.items():
                values=np.asarray(arm['values'],dtype=np.float32).astype(float)
                if values.shape!=reference.shape or not np.isfinite(values).all():raise ValueError('invalid replacement state')
                result[name].append({'scenario':row['scenario'],'residual_mse':float(np.mean((values-reference)**2))})
    return result


def condensation_batches(root, reports):
    batches=[]
    for scope,item in reports.items():
        base,rank=scope.rsplit('-r',1)
        report=json.loads((root/f'evaluation-{scope}/report.json').read_text())
        artifacts={name:{**value,'candidate_id':f'{name}@r{rank}'} for name,value in item['fit'].items() if name!='fit'}
        for artifact in artifacts.values():verify_artifact(artifact)
        batches.append({'scope':base,'data_key':digest(root/'condensation_final-cases.jsonl'),'report':report,'artifacts':artifacts,'geometric':probe_geometric(root/f'evaluation-{scope}/probes.jsonl',artifacts)})
    return batches


def transfer_batches(root,protocol):
    for artifacts in protocol['candidates'].values():
        for artifact in artifacts.values():verify_artifact(artifact)
    return [{'scope':key,'data_key':protocol['cases']['evaluation'],'report':json.loads((root/f'evaluation-{key}/report.json').read_text()),
        'artifacts':protocol['candidates'][key],
        'geometric':probe_geometric(root/f'evaluation-{key}/probes.jsonl',protocol['candidates'][key])} for key in protocol['scopes']]


def replay_study(root, policy=None):
    protocol=json.loads((root/'protocol.json').read_text());result=json.loads((root/'results.json').read_text())
    if result['protocol_sha256']!=digest(root/'protocol.json'):raise ValueError('study protocol binding changed')
    schema=protocol['schema']
    if schema=='alc-finite-condensation-protocol.v1':
        cases=root/'condensation_final-cases.jsonl';expected=protocol['final_cases_sha256']
        batches=condensation_batches(root,result['groups'])
    elif schema in ('alc-measurement-transfer-protocol.v1','alc-balanced-measurement-protocol.v1','alc-context-downstream-protocol.v1'):
        cases=root/'evaluation-cases.jsonl';expected=protocol['cases']['evaluation']
        batches=transfer_batches(root,protocol)
    else: raise ValueError('unsupported measured study schema')
    if digest(cases)!=expected:raise ValueError('study cases changed')
    from calibration_cases import verify
    case_rows={c['scenario']:c for c in map(json.loads,cases.read_text().splitlines())}
    for batch in batches:
        for scenario,endpoint in batch['report']['reference_tasks'].items():
            if scenario not in case_rows or verify(case_rows[scenario])!=endpoint['expected_choice']:raise ValueError('evaluation task binding changed')
        if schema=='alc-finite-condensation-protocol.v1':
            # Canonical aliases identify the original rank-specific native directory.
            alias=next(iter(batch['artifacts'].values()))['candidate_id'];rank=alias.rsplit('@r',1)[1]
            folder=root/f"evaluation-{batch['scope']}-r{rank}"
        else:folder=root/f"evaluation-{batch['scope']}"
        provenance=json.loads((folder/'provenance.json').read_text())
        if (provenance['status']!='complete' or digest(folder/'results.jsonl')!=provenance['results_sha256'] or
                digest(folder/'probes.jsonl')!=provenance['probes_sha256'] or provenance['sources']!=protocol['sources'] or
                provenance['binary_sha256']!=protocol['binaries']['llama-alc-functional']['sha256']):
            raise ValueError('native evaluation provenance changed')
        checked=summarize(folder/'results.jsonl',batch['report']['reference_tasks'])
        checked['probe_manifest']=batch['report']['probe_manifest']
        if any(k not in checked or checked[k]!=v for k,v in batch['report'].items()):raise ValueError('saved native summary differs from measured records')
        batch['report']=checked

    output=evaluate_batches(batches,policy)
    output['analysis_sources']={name:digest(Path(__file__).with_name(name)) for name in ('pareto.py','representation_evaluation.py')}
    output['source_study']={'protocol_sha256':digest(root/'protocol.json'),'results_sha256':digest(root/'results.json'),
        'selection_mode':'replay of completed measurements; any supplied limits are retrospective'}
    return output


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('study',type=Path);parser.add_argument('output',type=Path);parser.add_argument('--policy',type=Path)
    args=parser.parse_args();policy=policy_from_dict(json.loads(args.policy.read_text())) if args.policy else None
    output=replay_study(args.study.resolve(),policy)
    if args.output.exists():raise FileExistsError('refusing to overwrite an existing report')
    args.output.write_text(json.dumps(output,indent=2,allow_nan=False)+'\n')
