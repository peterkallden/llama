"""Registered positive-contract conditioning and causal state-transfer study; no training."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from artifacts.captures import read_reference_capture
from artifacts.provenance import digest,write,snapshot_sources,verify_sources,verify_bindings,snapshot_model_presentation,execution_libraries
from evaluation.material_downstream import summarize_material
from evaluation.contract_learning import summarize_contract,matches_subset
from runtime.positive_contract import positive_inputs,write_state_probes,CONDITIONS


def read_jsonl(path): return [json.loads(line) for line in path.read_text().splitlines()]
def logits(path): return {r['scenario']:r['values'] for r in read_jsonl(path) if r['kind']=='logits'}


def register(args):
    source=args.training; baseline=args.baseline
    if (source/'invalid-study.json').exists():raise ValueError('invalid diagnostic source')
    parent=json.loads((source/'protocol.json').read_text());result=json.loads((source/'results.json').read_text())
    prior=json.loads((baseline/'results.json').read_text());bp=json.loads((baseline/'protocol.json').read_text())
    if (result['protocol_sha256']!=digest(source/'protocol.json') or prior['protocol_sha256']!=digest(baseline/'protocol.json') or
            bp['training']!=str(source) or prior['native_sha256']!=digest(baseline/'native.jsonl') or
            result['capture']['observed_sha256']!=digest(source/'capture/observed.jsonl') or digest(source/'cases.jsonl')!=parent['cases_sha256']):
        raise ValueError('baseline source identity differs')
    verify_sources(parent['sources'],source/'sources');verify_sources(bp['sources'],baseline/'sources')
    verify_bindings(bp['input_bindings'])
    capsule=json.loads(args.capsule.read_text());expectations=json.loads(args.expectations.read_text())
    if capsule['source_downstream_protocol_sha256']!=digest(baseline/'protocol.json'):raise ValueError('capsule producer differs')
    original={r['scenario']:r for r in prior['report']['responses'] if r['arm']=='original' and 'tool_parse_valid' in r}
    cases=[c for c in read_jsonl(source/'cases.jsonl') if c['scenario'] in original]
    if set(expectations)!={c['scenario'] for c in cases}:raise ValueError('intent expectation coverage differs')
    if {c['split'] for c in cases}!={'train','evaluation'}:raise ValueError('missing source partitions')
    variants=positive_inputs(cases,capsule,original)
    receipts={r['scenario']:r for r in read_jsonl(source/'preflight.jsonl') if r['kind']=='tokenization'}
    if any(receipts[c['scenario']]['model_tools']!=capsule['tool_contracts'] for c in cases):raise ValueError('capsule tool contracts differ')
    if any(not matches_subset(item['parsed_call'],expectations[item['scenario']]) for item in capsule['positive_examples']):
        raise ValueError('positive example fails registered intent fields')
    if len(variants)>32 or not 1<=args.response_tokens<=256:raise ValueError('native study budget exceeded')
    root=args.output;root.mkdir(parents=True,exist_ok=False)
    (root/'cases.jsonl').write_text(''.join(json.dumps(c)+'\n' for c in variants))
    bound={str(p):digest(p) for p in (source/'protocol.json',source/'results.json',source/'cases.jsonl',source/'preflight.jsonl',
        source/'capture/provenance.json',source/'capture/observed.jsonl',baseline/'protocol.json',baseline/'results.json',baseline/'native.jsonl',args.capsule,args.expectations)}
    bound.update(snapshot_model_presentation(root));bound.update(execution_libraries(args.observer));bound.update(execution_libraries(args.functional))
    write(root/'protocol.json',{'schema':'alc-positive-contract-study.v1','sources':snapshot_sources(root),'input_bindings':bound,
        'training':str(source),'baseline':str(baseline),'model':parent['model'],'model_sha256':parent['model_sha256'],
        'observer':str(args.observer),'observer_sha256':digest(args.observer),'functional':str(args.functional),'functional_sha256':digest(args.functional),
        'cases_sha256':digest(root/'cases.jsonl'),'base_cases':cases,'variant_cases':variants,'expectations':expectations,
        'execution':{k:parent[k] for k in ('gpu_layers','cache_type','context_size','max_prompt_tokens')},'response_tokens':args.response_tokens,
        'conditions':list(CONDITIONS),'selection':'all conditions frozen before execution; no winner or acceptance policy',
        'learning':'none; distinguish prompt conditioning and one-boundary state transfer from learned transfer',
        'positive_material':'only parser-verified training responses; held-out answers excluded',
        'limitations':'reused historical tasks, same underlying aggregation scenario; not novel generalization; no host tool execution',
        'production_eligible':False})
    write(root/'registration.json',{'protocol_sha256':digest(root/'protocol.json')})
    print('Registered',len(cases),'base contexts;',len(variants),'new positive views; baselines reused',flush=True)


def unchanged(root,p):
    if digest(root/'protocol.json')!=json.loads((root/'registration.json').read_text())['protocol_sha256']:raise ValueError('protocol changed')
    verify_sources(p['sources']);verify_bindings(p['input_bindings'])
    verify_bindings({p['model']:p['model_sha256'],p['observer']:p['observer_sha256'],p['functional']:p['functional_sha256'],str(root/'cases.jsonl'):p['cases_sha256']})


def native(root,folder,p,parent,reference,cases,replacements=None,cached=None,arm_names=None):
    folder.mkdir();manifest=write_state_probes(folder,parent,reference,cases,p['response_tokens'],replacements,arm_names)
    write(folder/'probe-manifest.json',manifest)
    e=p['execution'];cmd=[p['functional'],'-m',p['model'],'-t','8','-c',str(e['context_size']),'-ngl',e['gpu_layers'],
        '-ctk',e['cache_type'],'-ctv',e['cache_type'],'--log-verbosity','3','--alc-probes',str(folder/'probes.jsonl'),'--alc-output',str(folder/'native.jsonl')]
    write(folder/'command.json',cmd)
    with (folder/'runtime.log').open('w') as log:subprocess.run(cmd,check=True,stdout=log,stderr=subprocess.STDOUT,env=os.environ.copy(),timeout=p.get('timeout_seconds'))
    report=summarize_material(folder/'native.jsonl',cases,cached,manifest['arm_names'],0)
    baseline=p.get('reference_execution')
    if baseline is None:baseline=json.loads((Path(p['baseline'])/'results.json').read_text())['report']['execution']
    for key in ('cache_type_k','cache_type_v','layer_devices','effective_n_gpu_layers'):
        if report['execution'][key]!=baseline[key]:raise ValueError('reference execution differs')
    write(folder/'report.json',report)
    return report


def run(root):
    p=json.loads((root/'protocol.json').read_text());unchanged(root,p);(root/'execution-started').mkdir(exist_ok=False)
    e=p['execution'];source=Path(p['training']);parent=json.loads((source/'protocol.json').read_text());layer=parent['prior_config']['binding']['layer']
    with (root/'preflight.log').open('w') as log:
        subprocess.run([p['observer'],'-m',p['model'],'-t','8','-c',str(e['context_size']),'-ngl',e['gpu_layers'],'-ctk',e['cache_type'],'-ctv',e['cache_type'],
            '--log-verbosity','3','--alc-cases',str(root/'cases.jsonl'),'--alc-output',str(root/'preflight.jsonl'),'--alc-chat','--alc-endpoint-only',
            '--alc-max-prompt-tokens',str(e['max_prompt_tokens']),'--alc-preflight','--alc-disabled'],check=True,stdout=log,stderr=subprocess.STDOUT)
    print('Full-context positive-view preflight complete',flush=True)
    subprocess.run([sys.executable,str(Path(__file__).with_name('run_experiment.py')),p['observer'],p['model'],str(root/'capture'),
        '--cases',str(root/'cases.jsonl'),'--capture-only','--chat','--endpoint-only','--gpu-layers',e['gpu_layers'],
        '--cache-type-k',e['cache_type'],'--cache-type-v',e['cache_type'],'--max-prompt-tokens',str(e['max_prompt_tokens']),'--context-size',str(e['context_size'])],check=True)
    cached=logits(root/'capture/observed.jsonl')
    if cached!=logits(root/'capture/disabled.jsonl'):raise ValueError('observer changes original logits')
    conditioned=read_reference_capture(root/'capture',layer,p['model_sha256'],fresh=True)
    print('Measuring positive prompt conditions',flush=True)
    cr=native(root,root/'conditioning',p,parent,conditioned,p['variant_cases'],cached=cached)
    base=read_reference_capture(source/'capture',layer,p['model_sha256'],fresh=True)
    replacements={c['scenario']:{} for c in p['base_cases']}
    for v in p['variant_cases']:replacements[v['base_scenario']][v['condition']]=conditioned.records[v['scenario']]['state']
    print('Measuring full-state transfer into ordinary prefixes; no extra prompt text',flush=True)
    tr=native(root,root/'state-transfer',p,parent,base,p['base_cases'],replacements,cached={s:v for s,v in logits(source/'capture/observed.jsonl').items() if s in replacements})
    prior=json.loads((Path(p['baseline'])/'results.json').read_text())['report']
    original={r['scenario']:r for r in prior['responses'] if r['arm']=='original'}
    replayed={r['scenario']:r for r in tr['responses'] if r['arm']=='original'}
    if any(replayed[s]['tokens']!=original[s]['tokens'] for s in replacements):raise ValueError('cached baseline answer differs')
    report=summarize_contract(p['base_cases'],p['variant_cases'],original,cr,tr,p['expectations'])
    with (root/'paired-state-candidates.jsonl').open('w') as stream:
        for v in p['variant_cases']:
            if v['split']!='train':continue
            b=base.records[v['base_scenario']];target=conditioned.records[v['scenario']]
            stream.write(json.dumps({'kind':'cross_context_state_candidate','base_scenario':v['base_scenario'],'view_scenario':v['scenario'],'condition':v['condition'],
                'binding':parent['prior_config']['binding'],'base_before':b['row']['before'],'base_after':b['state'].tolist(),'target_after':target['state'].tolist(),
                'base_capture_sha256':digest(source/'capture/observed.jsonl'),'target_capture_sha256':digest(root/'capture/observed.jsonl'),
                'meaning':'not an original-reference FFN residual target; no training performed'})+'\n')
    unchanged(root,p)
    write(root/'results.json',{'schema':'alc-positive-contract-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'report':report,'controls':{'disabled_observed_identical':True,'cached_baseline_answers_identical':True,'identity_replay_exact':True},
        'outputs':{str(f.relative_to(root)):digest(f) for f in (root/'capture/observed.jsonl',root/'conditioning/native.jsonl',root/'state-transfer/native.jsonl',root/'paired-state-candidates.jsonl')},
        'training_performed':False,'original_model_unchanged':True,'production_eligible':False})
    print('Positive contract and state-transfer study complete',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);commands=parser.add_subparsers(dest='command',required=True)
    registration=commands.add_parser('register')
    for name in ('training','baseline','capsule','expectations','observer','functional','output'):registration.add_argument(name,type=lambda s:Path(s).resolve())
    registration.add_argument('--response-tokens',type=int,default=128)
    execute=commands.add_parser('run');execute.add_argument('output',type=lambda s:Path(s).resolve())
    args=parser.parse_args()
    if args.command=='register':register(args)
    else:run(args.output)
