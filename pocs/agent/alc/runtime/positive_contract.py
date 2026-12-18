"""Frozen positive-view inputs and state probes; no task labels or learner updates."""
import copy
import json
from artifacts.learning_material import key

CONDITIONS = ('slot_explanation', 'verified_examples', 'combined')


def positive_inputs(cases, capsule, original_responses):
    if capsule.get('schema') != 'alc-positive-dsl-contract-proposal.v1': raise ValueError('unsupported positive capsule')
    by_id = {c['scenario']:c for c in cases}; seen = set(); examples = []
    for item in capsule['positive_examples']:
        scenario = item['scenario']
        if scenario not in by_id or scenario in seen or by_id[scenario]['split'] != 'train' or item.get('partition') != 'train':
            raise ValueError('positive examples must be distinct training sources')
        seen.add(scenario); reference = original_responses[scenario]
        if (reference.get('tool_parse_valid') is not True or item['correct_response'] != reference['text'] or
                item['parsed_call'] != reference.get('tool_call')):
            raise ValueError('positive example differs from parser-verified original')
        chat = by_id[scenario]['chat']
        if item['request'] != chat.get('prompt'): raise ValueError('positive example request differs')
        examples.append('Request: '+item['request']+'\nCorrect response:\n'+item['correct_response'])
    explanation = capsule['derived_slot_explanation']
    if not examples or not isinstance(explanation,str) or not explanation.strip(): raise ValueError('empty positive material')
    demonstrations = 'Verified examples of the declared tool contract:\n\n'+'\n\n'.join(examples)
    supplements = {'slot_explanation':explanation, 'verified_examples':demonstrations,
        'combined':explanation+'\n\n'+demonstrations}
    result = []
    for case in cases:
        for condition in CONDITIONS:
            chat = copy.deepcopy(case['chat'])
            messages = chat.pop('messages',None)
            if messages is None: messages = [{'role':'user','content':chat.pop('prompt')}]
            chat['messages'] = [{'role':'system','content':supplements[condition]},*messages]
            result.append({'scenario':'positive-'+key({'base':case['scenario'],'condition':condition,'chat':chat})[:24],
                'base_scenario':case['scenario'],'condition':condition,'split':case['split'],'chat':chat})
    return result


def probe_manifest(parent, reference, count, arms, response_tokens):
    return {'schema':'alc-functional-probes.v1','model_path':parent['model'],'model_sha256':parent['model_sha256'],
        'architecture':reference.manifest['architecture'],'width':reference.manifest['width'],
        'patch_layer':parent['prior_config']['binding']['layer']+1,'horizon':0,'prefix_replay':'state_seq',
        'chat':True,'unlabeled':True,'max_prompt_tokens':parent['max_prompt_tokens'],
        'prefill_batch':reference.manifest['prefill_batch'],'response_tokens':response_tokens,
        'export_reference_logits':True,'scenarios':count,'arm_names':arms}


def write_state_probes(folder, parent, reference, cases, response_tokens, replacements=None, arm_names=None):
    """Identity and explicit alternative states; alternate views are not FFN residual targets."""
    arms = arm_names if arm_names is not None else (['identity',*CONDITIONS] if replacements is not None else ['identity'])
    if not arms or arms[0]!='identity' or len(arms)!=len(set(arms)): raise ValueError('invalid probe arms')
    manifest = probe_manifest(parent,reference,len(cases),arms,response_tokens)
    with (folder/'probes.jsonl').open('w') as stream:
        stream.write(json.dumps(manifest)+'\n')
        for case in cases:
            rec = reference.records[case['scenario']]; states = {'identity':rec['state']}
            if replacements is not None: states.update(replacements[case['scenario']])
            if set(states) != set(arms): raise ValueError('incomplete alternative state coverage')
            stream.write(json.dumps({'scenario':case['scenario'],'split':case['split'],'chat':case['chat'],
                'tokens':rec['tokens'],'reference_after':rec['state'].tolist(),'choice_tokens':[],'choices_text':[],
                'arms':[{'name':name,'values':states[name].tolist()} for name in arms],
                'sensitivity_pairs':[]},allow_nan=False)+'\n')
    return manifest
