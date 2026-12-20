"""Bound source/task readiness before any natural-repair study or size selection."""
import argparse
import json
from pathlib import Path
from artifacts.provenance import digest,verify_bindings,write,snapshot_sources
from pareto import policy_from_dict
from runtime.repair_study import study_readiness,validate_schedule


def assess(dataset_path,config_path,output):
    data=json.loads(dataset_path.read_text());config=json.loads(config_path.read_text())
    if data.get('schema')!='alc-repair-study-subjects.v1' or config.get('schema')!='alc-repair-study-config.v1':
        raise ValueError('unsupported study data/config schema')
    verify_bindings(data['input_bindings'])
    ready=study_readiness(data['subjects'],config['requirements'])
    reasons=list(ready['reasons'])
    if ready['ready']:validate_schedule(data['subjects'],data['batches'],config['minimum_updates'])
    policy=config.get('acceptance_policy')
    if policy is not None:policy_from_dict(policy)
    else:reasons.append('explicit behavioral acceptance limits have not been supplied')
    output.mkdir(parents=True,exist_ok=False)
    result={'schema':'alc-repair-study-assessment.v1','sources':snapshot_sources(output),
        'input_bindings':{str(dataset_path):digest(dataset_path),str(config_path):digest(config_path),**data['input_bindings']},
        'readiness':ready,'study_ready':not reasons,'blocking_reasons':reasons,'selected':None,'model_execution':False,
        'updates_executed':0,'natural_generalization_demonstrated':False,'production_eligible':False,
        'note':'A ready data assessment does not certify fresh pair verification or measured quality. Run the existing native verifier/evaluator seams before any candidate selection.'}
    write(output/'assessment.json',result)
    return result


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('dataset','config','output'):parser.add_argument(name,type=lambda s:Path(s).resolve())
    args=parser.parse_args();result=assess(args.dataset,args.config,args.output)
    print(json.dumps({k:result[k] for k in ('study_ready','blocking_reasons','selected','model_execution')},indent=2))
