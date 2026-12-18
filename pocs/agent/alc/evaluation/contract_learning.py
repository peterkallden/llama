"""Prompt-relative checks for a registered study, outside numerical learning."""


def matches_subset(actual, expected):
    if isinstance(expected,dict):
        return isinstance(actual,dict) and all(k in actual and matches_subset(actual[k],v) for k,v in expected.items())
    if isinstance(expected,list):
        return isinstance(actual,list) and len(actual)==len(expected) and all(matches_subset(a,e) for a,e in zip(actual,expected))
    return type(actual) is type(expected) and actual==expected


def score_response(response, expected):
    parsed = response.get('tool_parse_valid') is True
    return {'parser_valid':parsed, 'intent_fields_match':parsed and matches_subset(response.get('tool_call'),expected),
        'stop':response['stop'],'text':response['text'],'tool_call':response.get('tool_call'),
        'parser_error':response.get('tool_parse_error',''), 'tokens':response['tokens']}


def summarize_contract(cases, variants, baseline_responses, conditioning, transfer, expectations):
    groups = {}; records = []
    cond = {(r['scenario'],r['arm']):r for r in conditioning['responses']}
    latent = {(r['scenario'],r['arm']):r for r in transfer['responses']}
    lookup = {(v['base_scenario'],v['condition']):v for v in variants}
    conditions = ['slot_explanation','verified_examples','combined']
    for case in cases:
        s = case['scenario']; expected = expectations[s]
        observations = {'cached_baseline':score_response(baseline_responses[s],expected)}
        for condition in conditions:
            variant = lookup[s,condition]
            observations['prompt_'+condition] = score_response(cond[variant['scenario'],'original'],expected)
            observations['state_'+condition] = score_response(latent[s,condition],expected)
        for name,row in observations.items():
            stat = groups.setdefault(case['split'],{}).setdefault(name,{'contexts':0,'parser_valid':0,'intent_fields_match':0,'length_limited':0})
            stat['contexts']+=1; stat['parser_valid']+=row['parser_valid'];stat['intent_fields_match']+=row['intent_fields_match'];stat['length_limited']+=row['stop']=='length'
        records.append({'scenario':s,'split':case['split'],'chat':case['chat'],'expected_intent_fields':expected,'observations':observations})
    return {'groups':groups,'cases':records,'meaning':'parser and explicit intent subset; no tool execution or independently novel task claim'}


def summarize_candidates(cases,report,expectations,arms):
    responses={(r['scenario'],r['arm']):r for r in report['responses']};groups={};records=[]
    for case in cases:
        s=case['scenario'];values={a:score_response(responses[s,a],expectations[s]) for a in arms}
        for name,row in values.items():
            stat=groups.setdefault(case['split'],{}).setdefault(name,{'contexts':0,'parser_valid':0,'intent_fields_match':0,'length_limited':0})
            stat['contexts']+=1;stat['parser_valid']+=row['parser_valid'];stat['intent_fields_match']+=row['intent_fields_match'];stat['length_limited']+=row['stop']=='length'
        records.append({'scenario':s,'split':case['split'],'observations':values})
    return {'groups':groups,'cases':records}
