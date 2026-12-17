"""Encode frozen predictor replacements; no reference execution or task truth."""
import json
import numpy as np
from artifacts.predictors import load_predictor, predict


def prepare_probe(folder, config, layer, reference, cases, candidates, endpoints, *, scoring_partitions=('evaluation',)):
    manifest, records = reference.manifest, reference.records
    parameters = {arm: load_predictor(item) for arm, item in candidates.items()}
    arms = ['identity', *parameters]
    probe = {'schema':'alc-functional-probes.v1','model_path':config['model'],'model_sha256':config['model_sha256'],
        'architecture':manifest['architecture'],'width':manifest['width'],'patch_layer':layer+1,'horizon':3,
        'scenarios':len(records),'arm_names':arms,'sensitivity_pairs_per_scenario':0,'prefix_replay':'state_seq',
        'scoring_partitions':list(scoring_partitions),'measure_response_profile':False,
        'task_metric':'existing authored-case labels in harness only; cached reference-forced continuation'}
    with (folder/'probes.jsonl').open('w') as stream:
        stream.write(json.dumps(probe)+'\n')
        for scenario, record in sorted(records.items()):
            before = np.asarray(record['row']['before']); state = record['state']; values = {'identity':state}
            for arm, p in parameters.items():
                values[arm] = (before+predict(p,before)).astype(np.float32).astype(float)
            stream.write(json.dumps({'scenario':scenario,'split':record['row']['split'],'text':cases[scenario]['text'],
                'tokens':record['tokens'],'reference_after':state.tolist(),'choice_tokens':endpoints[scenario]['choice_tokens'],
                'choices_text':cases[scenario]['choices_text'],'arms':[{'name':arm,'values':v.tolist()} for arm,v in values.items()],
                'sensitivity_pairs':[]},allow_nan=False)+'\n')
    return probe
