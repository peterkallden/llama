"""Observed correction-preservation gates, outside the numerical predictor."""
import copy
import math
from artifacts.learning_material import key

DEFAULTS={'max_lost':0,'max_unknown':0,'min_coverage':1.,'max_cases':128}


def policy(value=None):
    if value is None:value={}
    if not isinstance(value,dict) or set(value)-set(DEFAULTS):raise ValueError('invalid preservation policy')
    result={**DEFAULTS,**value}
    for name in ('max_lost','max_unknown','max_cases'):
        if type(result[name])is not int or not (1 if name=='max_cases' else 0)<=result[name]<=4096:
            raise ValueError('invalid preservation count budget')
    if type(result['min_coverage'])not in (int,float) or not math.isfinite(result['min_coverage']) or not 0<=result['min_coverage']<=1:
        raise ValueError('invalid preservation coverage')
    return result


def source(subject):
    raw=subject.get('_preservation_source',subject)
    return copy.deepcopy({k:v for k,v in raw.items() if k not in ('id','pair','case','_source_scenarios') and not k.startswith('_preservation')})


def case_key(subject):return key(source(subject))


def reference(subject):
    spec=source(subject);bindings=copy.deepcopy(subject.get('_preservation_bindings',{}))
    return {'case_key':key(spec),'source_sha256':key({'subject':spec,'input_bindings':bindings}),
        'subject':spec,'input_bindings':bindings,
        'base_scenario':subject.get('case',{}).get('scenario') or subject.get('pair',{}).get('base_scenario')}


def entry(subject,representation,verdict):
    if verdict.get('known')is not True or verdict.get('passed')is not True:
        raise ValueError('registration requires observed successful behavior')
    return {**reference(subject),
        'registration':{'representation_identity':representation,'verdict':copy.deepcopy(verdict)}}


def validate_entry(value):
    if (value.get('case_key')!=key(value['subject']) or
            value.get('source_sha256')!=key({'subject':value['subject'],'input_bindings':value['input_bindings']}) or
            value.get('registration',{}).get('verdict',{}).get('known')is not True or
            value['registration']['verdict'].get('passed')is not True or
            not value['registration'].get('representation_identity')):
        raise ValueError('invalid preservation registration')
    return value


def receipt(representation,scope,observations,limits=None):
    """Missing/unknown observations reduce verified coverage, never become passes.

    Scope is the declared protected set, not just rows the evaluator returned.
    observations maps stable case keys to host verifier results.
    """
    limits=policy(limits);seen=set();rows=[]
    for item in sorted(scope,key=lambda s:s['case_key']):
        identity=item['case_key']
        if identity in seen or not identity or not item.get('source_sha256'):
            raise ValueError('invalid/duplicate protected case')
        seen.add(identity);value=observations.get(identity,{})
        if value and (type(value.get('known'))is not bool or type(value.get('passed'))is not bool):
            raise ValueError('explicit known/pass preservation verdicts required')
        rows.append({'case_key':identity,'source_sha256':item['source_sha256'],
                     'known':value.get('known',False),'passed':value.get('passed',False)})
    if set(observations)-seen:raise ValueError('unexpected preservation observation')
    known=sum(r['known'] for r in rows);lost=[r['case_key'] for r in rows if r['known'] and not r['passed']]
    unknown=[r['case_key'] for r in rows if not r['known']];coverage=known/len(rows) if rows else 1.
    reasons=[]
    if len(rows)>limits['max_cases']:reasons.append('protected case budget exceeded')
    if len(lost)>limits['max_lost']:reasons.append('lost corrections exceed limit')
    if len(unknown)>limits['max_unknown']:reasons.append('unknown corrections exceed limit')
    if coverage<limits['min_coverage']:reasons.append('verified coverage below minimum')
    result={'schema':'alc-preservation-receipt.v1','representation_identity':representation,
        'scope_sha256':key([{k:r[k] for k in ('case_key','source_sha256')} for r in rows]),
        'cases':rows,'policy':limits,'declared_cases':len(rows),'known_cases':known,'coverage':coverage,
        'lost_case_keys':lost,'unknown_case_keys':unknown,'accepted':not reasons,'reasons':reasons,
        'scope':'observed retention of declared learned corrections; not held-out generalization'}
    result['receipt_sha256']=key(result)
    return result


def verify_receipt(value,representation):
    if not isinstance(value,dict) or value.get('schema')!='alc-preservation-receipt.v1':
        raise ValueError('candidate-bound preservation receipt required')
    rebuilt=receipt(representation,value['cases'],{r['case_key']:r for r in value['cases']},value['policy'])
    if value!=rebuilt or value['accepted']is not True:
        raise ValueError('invalid/rejected preservation receipt or representation changed')
    return value


def verify_transition(parent_replay,next_replay,value,representation):
    """Prevent a candidate from dropping its parent's declared protection scope."""
    verify_receipt(value,representation)
    old=(parent_replay or {}).get('preservation',{})
    new=(next_replay or {}).get('preservation',{})
    measured={r['case_key']:r for r in value['cases']}
    previous={v['case_key']:validate_entry(v) for v in old.get('cases',[])}
    following={v['case_key']:validate_entry(v) for v in new.get('cases',[])}
    if len(following)!=len(new.get('cases',[])):raise ValueError('duplicate protected registration')
    for identity,item in previous.items():
        if identity not in following or following[identity]['source_sha256']!=item['source_sha256']:
            raise ValueError('protected registration disappeared or changed')
    for identity,item in following.items():
        actual=measured.get(identity,{})
        if actual.get('source_sha256')!=item['source_sha256']:
            raise ValueError('preservation receipt does not bind protected registration')
        if identity not in previous and (item['registration']['representation_identity']!=representation or
                actual.get('known')is not True or actual.get('passed')is not True):
            raise ValueError('new protection requires this candidate to pass')
    old_unknown={v['case_key']:v for v in old.get('unresolved_legacy',[])}
    new_unknown={v['case_key']:v for v in new.get('unresolved_legacy',[])}
    if any(new_unknown.get(k)!=v for k,v in old_unknown.items()):
        raise ValueError('unresolved legacy protection disappeared')
    for identity,item in new_unknown.items():
        if measured.get(identity,{}).get('source_sha256')!=item['source_sha256']:
            raise ValueError('unresolved protection missing from measured scope')
    return value
