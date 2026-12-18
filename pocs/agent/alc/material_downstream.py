"""Frozen v12/v18 comparison on existing imported-context captures; no learning."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import numpy as np
from artifacts.captures import read_reference_capture
from artifacts.predictors import load_predictor, predict, verify_artifact
from artifacts.provenance import digest, snapshot_sources, verify_bindings, verify_sources, write, snapshot_model_presentation, execution_libraries
from evaluation.material_downstream import summarize_material


def register(args):
    source = args.training
    if (source/"invalid-study.json").exists(): raise ValueError("invalid diagnostic study cannot be evaluated as an accepted run")
    result = json.loads((source/'results.json').read_text()); parent = json.loads((source/'protocol.json').read_text())
    if result['protocol_sha256'] != digest(source/'protocol.json'): raise ValueError('training protocol changed')
    if digest(source/'capture/observed.jsonl') != result['capture']['observed_sha256']: raise ValueError('training capture changed')
    if digest(source/'cases.jsonl') != parent['cases_sha256']: raise ValueError('training cases changed')
    candidates = {'before':result['frozen_prior'], 'after':result['history'][-1]['artifact']}
    for item in candidates.values(): verify_artifact(item)
    if len({a['parameter_bytes'] for a in candidates.values()}) != 1: raise ValueError('unequal parameter budgets')
    if not 1 <= args.response_tokens <= 256: raise ValueError('invalid response budget')
    root = args.output; root.mkdir(parents=True,exist_ok=False)
    cases = [json.loads(line) for line in (source/'cases.jsonl').read_text().splitlines()]
    layer = parent['prior_config']['binding']['layer']
    reference = read_reference_capture(source/'capture', layer, parent['model_sha256'], fresh=True)
    parameters = {arm:load_predictor(item) for arm,item in candidates.items()}
    manifest = {'schema':'alc-functional-probes.v1','model_path':parent['model'],'model_sha256':parent['model_sha256'],
        'architecture':reference.manifest['architecture'],'width':reference.manifest['width'],'patch_layer':layer+1,
        'horizon':3,'prefix_replay':'state_seq','chat':True,'unlabeled':True,'max_prompt_tokens':parent['max_prompt_tokens'],
        'prefill_batch':reference.manifest['prefill_batch'],'response_tokens':args.response_tokens,
        'export_reference_logits':True,'scenarios':len(cases),'arm_names':['identity',*candidates]}
    if set(reference.records) != {c['scenario'] for c in cases}: raise ValueError('case/reference coverage differs')
    with (root/'probes.jsonl').open('w') as stream:
        stream.write(json.dumps(manifest)+'\n')
        for case in cases:
            rec = reference.records[case['scenario']]; before = np.asarray(rec['row']['before'],dtype=np.float32)
            values = {'identity':rec['state']}
            values.update({a:before+predict(p,before) for a,p in parameters.items()})
            stream.write(json.dumps({'scenario':case['scenario'],'split':case['split'],'chat':case['chat'],
                'tokens':rec['tokens'],'reference_after':rec['state'].tolist(),'choice_tokens':[],'choices_text':[],
                'arms':[{'name':a,'values':v.tolist()} for a,v in values.items()],'sensitivity_pairs':[]},allow_nan=False)+'\n')
    bindings = {str(source/name):digest(source/name) for name in ('protocol.json','results.json','cases.jsonl','capture/observed.jsonl','capture/provenance.json')}
    bindings.update({item['path']:item['sha256'] for item in candidates.values()})
    bindings.update(snapshot_model_presentation(root))
    bindings.update(execution_libraries(args.binary))
    write(root/'protocol.json', {'schema':'alc-material-downstream.v1','sources':snapshot_sources(root),'training':str(source),
        'input_bindings':bindings,'model':parent['model'],'model_sha256':parent['model_sha256'],
        'binary':str(args.binary),'binary_sha256':digest(args.binary),'probes_sha256':digest(root/'probes.jsonl'),
        'manifest':manifest,'gpu_layers':parent['gpu_layers'],'cache_type':parent['cache_type'],
        'context_size':parent['context_size'],'candidates':candidates,
        'inference':'single fixed prompt-end FFN residual replacement; original model on all subsequent tokens',
        'distribution':'endpoint plus three original-reference-forced continuation steps',
        'responses':'greedy independent continuations; eog or registered token cap, no grammar/sampling/host tool execution',
        'evaluation':'same recorded contexts; held-out means excluded from latest updates, not independent historical novelty',
        'training_performed':False,'production_eligible':False})
    write(root/'registration.json',{'protocol_sha256':digest(root/'protocol.json')})
    print('Registered frozen downstream comparison',len(cases),'contexts',flush=True)


def unchanged(root,p):
    if digest(root/'protocol.json') != json.loads((root/'registration.json').read_text())['protocol_sha256']: raise ValueError('protocol changed')
    verify_sources(p['sources']); verify_bindings(p['input_bindings'])
    verify_bindings({p['model']:p['model_sha256'],p['binary']:p['binary_sha256'],str(root/'probes.jsonl'):p['probes_sha256']})


def run(root):
    p = json.loads((root/'protocol.json').read_text()); unchanged(root,p)
    (root/'execution-started').mkdir(exist_ok=False)
    cmd = [p['binary'],'-m',p['model'],'-t','8','-c',str(p['context_size']),'-ngl',p['gpu_layers'],
        '-ctk',p['cache_type'],'-ctv',p['cache_type'],'--log-verbosity','3',
        '--alc-probes',str(root/'probes.jsonl'),'--alc-output',str(root/'native.jsonl')]
    write(root/'command.json',cmd)
    with (root/'runtime.log').open('w') as log: subprocess.run(cmd,check=True,stdout=log,stderr=subprocess.STDOUT,env=os.environ.copy())
    source = Path(p['training']); cases = [json.loads(line) for line in (source/'cases.jsonl').read_text().splitlines()]
    cached = {r['scenario']:r['values'] for r in map(json.loads,(source/'capture/observed.jsonl').read_text().splitlines()) if r['kind']=='logits'}
    report = summarize_material(root/'native.jsonl',cases,cached,p['manifest']['arm_names'],p['manifest']['horizon'])
    reference_manifest = json.loads((source/'capture/observed.jsonl').open().readline())
    for key in ('cache_type_k','cache_type_v','layer_devices','effective_n_gpu_layers'):
        if report['execution'][key] != reference_manifest[key]: raise ValueError('execution placement/precision differs')
    unchanged(root,p)
    write(root/'results.json',{'schema':'alc-material-downstream-results.v1','protocol_sha256':digest(root/'protocol.json'),
        'native_sha256':digest(root/'native.jsonl'),'report':report,'no_training':True,'production_eligible':False})
    print('Frozen downstream comparison complete; cached original and identity controls exact',flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__); commands = parser.add_subparsers(dest='command',required=True)
    registration = commands.add_parser('register')
    for name in ('training','binary','output'): registration.add_argument(name,type=lambda s:Path(s).resolve())
    registration.add_argument('--response-tokens',type=int,default=128)
    execution = commands.add_parser('run'); execution.add_argument('output',type=lambda s:Path(s).resolve())
    args = parser.parse_args()
    if args.command == 'register': register(args)
    else: run(args.output)
