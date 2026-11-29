"""Balanced fractional design: each template/language/content has all functions."""
import hashlib
import json
from pathlib import Path
import sys


def generate(output):
    output=Path(output);output.mkdir(parents=True,exist_ok=True)
    families={
        'development': [('spoon','fork','cupboard','basket'),('badge','coin','case','pouch')],
        'evaluation': [('glove','scarf','locker','crate'),('ribbon','button','drawer','tin')],
    }
    # Keep object/location spellings constant across languages to separate surface
    # syntax/language from entity identity. Names are quoted in both languages.
    manifest=dict(schema='attention-study.v1',sources=[7,11],destinations=[2,4],pairs=[[7,2],[11,4]],attention_layer=16,
        alpha=.03,beta=1,flash_attention=False,anchors=['write','read','late'],
        read_rule_candidates=['entity','question_start'],read_rule_selection='maximum baseline mean attention mass to old/write positions; entity wins ties',
        control_seed=20261129,causal_restoration_anchor='write',cache_restoration_layer=16,head_selection=False,splits={})
    for split,items in families.items():
        rows=[]
        for family,(target,other,old,new) in enumerate(items):
            for template in [0,1]:
                language='en' if (family+template)%2==0 else 'sv'
                for operation in ['retrieval','update','distractor']:
                    if language=='en':
                        initial=f'The "{target}" is in the "{old}". The "{other}" is in the "{new}". '
                        action={'retrieval':f'A worker examines the "{target}" without moving it.',
                            'update':f'A worker moves the "{target}" to the "{new}".',
                            'distractor':f'A worker moves the "{other}" to the "{old}".'}[operation]
                        question=f'Where is the "{target}" now?' if template==0 else f'Give the current location of the "{target}".'
                        system='Answer with only the quoted location name.'
                        old_state=f'The "{target}" is in the "{old}"'
                    else:
                        initial=f'Föremålet "{target}" finns i "{old}". Föremålet "{other}" finns i "{new}". '
                        action={'retrieval':f'En person undersöker "{target}" utan att flytta det.',
                            'update':f'En person flyttar "{target}" till "{new}".',
                            'distractor':f'En person flyttar "{other}" till "{old}".'}[operation]
                        question=f'Var finns "{target}" nu?' if template==0 else f'Ange den nuvarande platsen för "{target}".'
                        system='Svara endast med platsens citerade namn.'
                        old_state=f'Föremålet "{target}" finns i "{old}"'
                    marker=' EVENT: ' if template==0 else ' CHANGE LOG: '
                    rows.append(dict(id=f'attn-{split}-{family}-{template}-{operation}',task_type='object_location',system=system,
                        user=initial+marker+action+' '+question,update_text=action,question_text=question,entity_text='"'+target+'"',
                        old_state_text=old_state,expected='"'+(new if operation=='update' else old)+'".',
                        incorrect='"'+(old if operation=='update' else new)+'".',control_case='control',family=family,template=template,language=language,operation=operation))
        rows.append(dict(id='control',task_type='spatial_relation',system='Answer briefly.',user='A is north of B.',update_text='north',expected='North.',incorrect='South.',control_case=rows[0]['id']))
        path=output/f'attention-{split}.jsonl';path.write_text(''.join(json.dumps(r,ensure_ascii=True)+'\n' for r in rows))
        manifest['splits'][split]=dict(file=path.name,sha256=hashlib.sha256(path.read_bytes()).hexdigest(),cases=[r['id'] for r in rows[:-1]])
    (output/'attention-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')


if __name__=='__main__':generate(sys.argv[1])
