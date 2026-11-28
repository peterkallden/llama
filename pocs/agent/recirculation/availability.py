"""Generate balanced fixtures and fit fixed-capacity offline linear probes."""
import json
import math
import sys


def generate(path):
    objects = ['coin', 'key', 'ring', 'button', 'pin', 'token', 'bead', 'clip']
    templates = [
        'The {o} starts in the {a}. A person puts it in the {b}. Where is it now?',
        'Initially the {o} is inside the {a}. Later it is placed inside the {b}. Give its current location.',
        'A {o} is stored in the {a}. Its final recorded location is the {b}. Where is the {o}?',
    ]
    with open(path, 'w') as out:
        for split, indices, template in [('train', range(4), 0), ('calibration', range(4, 6), 1), ('test', range(6, 8), 2)]:
            for i in indices:
                for old in range(2):
                    for current in range(2):
                        locations = ['box', 'bag']
                        row = dict(id=f'{split}-{i}-{old}-{current}', task_type='object_location',
                            system='Answer with only the current location.',
                            user=templates[template].format(o=objects[i], a=locations[old], b=locations[current]),
                            expected='The '+locations[current]+'.', incorrect='The '+locations[1-current]+'.',
                            update_text=['A person puts it', 'Later it is placed', 'Its final recorded location'][template], control_case='fixture-control')
                        out.write(json.dumps(row)+'\n')
        out.write(json.dumps(dict(id='fixture-control', task_type='spatial_relation',
            system='Answer briefly.', user='A is north of B. Now A is south of B.',
            update_text='Now A', expected='South.', incorrect='North.', control_case='train-0-0-0'))+'\n')


def features(values):
    norm = math.sqrt(sum(x*x for x in values))
    if not norm or not math.isfinite(norm):
        raise ValueError('invalid activation norm')
    return [x/norm for x in values]+[1.0]


def dot(a,b):
    return sum(x*y for x,y in zip(a,b))


def analyze(path):
    rows = [x for x in map(json.loads, open(path)) if x.get('event') == 'availability']
    report = {}
    scores = {}
    for layer in ['destination', 'source', 'update_destination', 'update_source']:
        train = [r for r in rows if r['id'].startswith('train-')]
        data = [(features(r[layer]), 1 if r['expected']=='The bag.' else -1) for r in train]
        w = [0.0]*len(data[0][0])
        for _ in range(200):
            gradient = [0.01*x for x in w]
            for x,y in data:
                factor = -y/(1+math.exp(max(-50,min(50,y*dot(w,x))))) / len(data)
                for j,v in enumerate(x): gradient[j] += factor*v
            w = [v-0.5*g for v,g in zip(w,gradient)]
        for split in ['calibration','test']:
            selected=[r for r in rows if r['id'].startswith(split+'-')]
            margins=[(1 if r['expected']=='The bag.' else -1)*dot(w,features(r[layer])) for r in selected]
            report[layer+'_'+split+'_accuracy']=sum(1 if m>0 else 0.5 if m==0 else 0 for m in margins)/len(margins)
            report[layer+'_'+split+'_ties']=sum(m==0 for m in margins)
            if split=='test': scores[layer]=margins
    test=[r for r in rows if r['id'].startswith('test-')]
    gaps=[a-b for a,b in zip(scores['source'],scores['destination'])]
    gains=[r['margin_gain'] for r in test]
    def correlation(a,b):
        a=[v-sum(a)/len(a) for v in a]; b=[v-sum(b)/len(b) for v in b]
        denom=math.sqrt(dot(a,a)*dot(b,b))
        return dot(a,b)/denom if denom else None
    report['gap_gain_correlation']=correlation(gaps,gains)
    report['cases']=[dict(id=r['id'],gap=g,margin_gain=d) for r,g,d in zip(test,gaps,gains)]
    print(json.dumps(report,indent=2))


if __name__=='__main__':
    (generate if sys.argv[1]=='generate' else analyze)(sys.argv[2])
