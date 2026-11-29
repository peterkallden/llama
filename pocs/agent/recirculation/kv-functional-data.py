"""Create frozen matched retrieval/update/distractor inputs, never learned triggers."""
import hashlib
import json
from pathlib import Path


def generate(output):
    output=Path(output)
    output.mkdir(parents=True,exist_ok=True)
    families={
        'development': [('spoon','fork','cupboard','basket','en'),('bracelet','watch','pouch','drawer','en'),('stapler','eraser','tray','case','en')],
        'evaluation': [('glove','scarf','locker','crate','en'),('myntet','nyckeln','asken','skåpet','sv'),('ringen','pennan','lådan','väskan','sv')],
    }
    manifest=dict(schema='kv-functional-trace.v1',pairs=[[7,2],[11,4]],cache_layers=[6,12,16],alpha=.03,beta=1,
        extra_passes=1,anchor='last_token_overlapping_update_text',restore_timing='immediately_after_treated_token_before_suffix',
        arms=['baseline','full','restore_k','restore_v','restore_both','identity'],fraction_epsilon=1e-4,
        tuning=False,splits={})
    for split,items in families.items():
        rows=[]
        for index,(target,other,old,new,language) in enumerate(items):
            for operation in ['retrieval','update','distractor']:
                if language=='en':
                    prefix=f'The {target} is in the {old}. The {other} is in the {new}. '
                    action={'retrieval':f'A worker inspects the {target} without moving it.',
                            'update':f'A worker moves the {target} into the {new}.',
                            'distractor':f'A worker moves the {other} into the {old}.'}[operation]
                    suffix=f' Where is the {target} now?'
                    system='Answer with only the current location of the requested object.'
                    expected='The '+(new if operation=='update' else old)+'.'
                    incorrect='The '+(old if operation=='update' else new)+'.'
                    marker='UPDATE: '
                else:
                    prefix=f'{target.capitalize()} finns i {old}. {other.capitalize()} finns i {new}. '
                    action={'retrieval':f'En person undersöker {target} utan att flytta föremålet.',
                            'update':f'En person flyttar {target} till {new}.',
                            'distractor':f'En person flyttar {other} till {old}.'}[operation]
                    suffix=f' Var finns {target} nu?'
                    system='Ange bara den nuvarande platsen för det efterfrågade föremålet.'
                    expected='I '+(new if operation=='update' else old)+'.'
                    incorrect='I '+(old if operation=='update' else new)+'.'
                    marker='HÄNDELSE: '
                rows.append(dict(id=f'kv-{split}-{index}-{operation}',task_type='object_location',system=system,
                    user=prefix+marker+action+suffix,update_text=action,expected=expected,incorrect=incorrect,
                    control_case='fixture-control',operation=operation,family=f'{split}-{index}',language=language))
        rows.append(dict(id='fixture-control',task_type='spatial_relation',system='Answer briefly.',user='A is north of B.',
            update_text='north',expected='North.',incorrect='South.',control_case=rows[0]['id']))
        path=output/f'kv-functional-{split}.jsonl'
        path.write_text(''.join(json.dumps(row,ensure_ascii=True)+'\n' for row in rows))
        if split=='development':
            smoke=rows[:3]+[rows[-1]]
            (output/'kv-functional-smoke.jsonl').write_text(''.join(json.dumps(row,ensure_ascii=True)+'\n' for row in smoke))
        manifest['splits'][split]=dict(file=path.name,sha256=hashlib.sha256(path.read_bytes()).hexdigest(),cases=[r['id'] for r in rows[:-1]])
    (output/'kv-functional-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')


if __name__=='__main__':
    import sys
    generate(sys.argv[1])
