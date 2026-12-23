"""Existing frozen capture, DSL continuation and native FlyDelta oracle adapters."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from artifacts.captures import read_reference_capture
from artifacts.learning_material import key
from artifacts.provenance import digest, write, verify_bindings, snapshot_sources, verify_sources, execution_libraries
from contract_learning import logits
from evaluation.material_downstream import summarize_material
from repair_state_learning import scores
from runtime.positive_contract import write_state_probes
from runtime.material_qualification import verification_key


def cases_for(request):
    cases = []; roles = {}
    fields = {'messages', 'prompt', 'tools', 'model_tools', 'tool_choice', 'json_schema',
              'grammar', 'tool_output_format', 'tool_presentation_prepared', 'tool_schema_source', 'response_contract'}
    for role, context in request['contexts'].items():
        chat = {name: value for name, value in context['payload'].items() if name != 'n_predict'}
        if set(chat) - fields or chat.get('tool_output_format') not in ('dsl', 'compact_dsl'):
            raise ValueError('recorded production DSL context required; prompt rewriting is not allowed')
        if chat.get('tool_schema_source') != 'builtin_catalog' and chat.get('tool_presentation_prepared') is not True:
            raise ValueError('recorded production catalog or prepared presentation required')
        scenario = 'qualification-' + key(chat)[:24]
        if scenario in roles.values(): raise ValueError('qualification roles share a model input')
        roles[role] = scenario
        split = request.get('producer_split','discovery') if request.get('route')=='reference_imitation' else 'discovery'
        if split == 'retention': split = 'validation'  # Preserve producer_split separately; never train.
        cases.append({'scenario': scenario, 'split': split, 'chat': chat})
    return cases, roles


def validate_response_contracts(report,cases):
    grammar={case['scenario']:bool(case.get('chat',{}).get('grammar')) for case in cases}
    for response in report['responses']:
        if grammar.get(response['scenario']) and response.get('recorded_grammar_applied') is not True:
            raise ValueError('recorded completion grammar was not replayed')


def validate_execution(actual, execution):
    if any(actual[name] != execution['cache_type'] for name in ('cache_type_k','cache_type_v')):
        raise ValueError('reference KV execution precision differs')
    if execution['gpu_layers'] != '0' and actual.get('effective_n_gpu_layers',0) < 1:
        raise ValueError('requested GPU reference execution was unavailable; CPU fallback is not admitted')


def verify_run(folder, request, execution):
    manifest_path = folder / 'verification.json'
    value = json.loads(manifest_path.read_text())
    if value.get('schema') != 'alc-frozen-qualification-run.v1' or value.get('verification_key') != verification_key(request):
        raise ValueError('cached qualification request differs')
    expected = execution_identity(execution)
    if value['execution_identity'] != expected: raise ValueError('cached qualification execution differs')
    verify_bindings(value['input_bindings'])
    verify_sources(value['sources'], folder / 'sources')
    for name, checksum in value['artifacts'].items():
        path = (folder / name).resolve()
        if not path.is_relative_to(folder.resolve()) or digest(path) != checksum:
            raise ValueError('qualification artifact changed')
    cases, roles = cases_for(request)
    actual_cases = [json.loads(line) for line in (folder / 'cases.jsonl').read_text().splitlines()]
    if actual_cases != cases: raise ValueError('cached model inputs differ from registered source contexts')
    capture = folder / 'capture'
    reference = read_reference_capture(capture, request['binding']['layer'], request['binding']['model_sha256'], fresh=True)
    if set(reference.records)!={case['scenario'] for case in cases}: raise ValueError('requested reference boundary is missing')
    if reference.manifest['architecture'] != request['binding']['architecture'] or reference.manifest['width'] != request['binding']['width']:
        raise ValueError('cached reference boundary differs')
    cached = logits(capture / 'observed.jsonl')
    if cached != logits(capture / 'disabled.jsonl'): raise ValueError('cached observer changes reference logits')
    if request.get('route') == 'reference_imitation':
        validate_execution(reference.manifest, execution)
        evidence = {'verification_key':verification_key(request),'binding':request['binding'],
            'reference_execution':True,'objective':'reference_imitation','semantic_verification':'model_assessed'}
        if value['evidence'] != evidence: raise ValueError('cached imitation evidence differs')
        return evidence
    report = summarize_material(folder / 'native/native.jsonl', cases, cached, ['identity'], 0)
    validate_execution(report['execution'],execution)
    validate_response_contracts(report,cases)
    observed=report['execution']['probe_manifest']
    if any(observed[name]!=expected for name,expected in (
            ('model_sha256',request['binding']['model_sha256']),('architecture',request['binding']['architecture']),
            ('width',request['binding']['width']),('patch_layer',request['binding']['layer']+1),
            ('response_tokens',execution['response_tokens']))):
        raise ValueError('native verification probe binding differs')
    # Recheck the semantic oracle on the actual stored original responses. A
    # boolean inserted into a receipt/manifest is never enough for admission.
    protocol = {'verifier_binary': execution['oracle'], 'links': [{'roles': roles, 'verifier': request['verifier'],
                'verifier_sha256': request['verifier_sha256']}]}
    with tempfile.TemporaryDirectory(prefix='alc-recheck-') as name:
        receipts = scores(Path(name), protocol, report,timeout=execution['timeout_seconds'])
    evidence = {'verification_key': verification_key(request), 'binding': request['binding'], 'reference_execution': True,
                'roles': {role: receipts[scenario] for role, scenario in roles.items()}}
    if value['evidence'] != evidence: raise ValueError('cached verdicts differ from bound native responses')
    return evidence


def execution_identity(execution):
    libraries={}
    for name in ('observer','functional','oracle'): libraries.update(execution_libraries(Path(execution[name])))
    return {**execution, 'binaries': {name: digest(Path(execution[name])) for name in ('observer', 'functional', 'oracle')},
            'libraries':libraries}


def capture_inputs(folder, request, execution):
    cases, roles = cases_for(request)
    folder.mkdir(parents=True, exist_ok=False)
    source_hashes = snapshot_sources(folder)
    write(folder / 'request.json', request)
    (folder / 'cases.jsonl').write_text(''.join(json.dumps(case) + '\n' for case in cases))
    inputs = {str(Path(execution[name])): digest(Path(execution[name])) for name in ('model', 'observer', 'functional', 'oracle')}
    if inputs[str(Path(execution['model']))] != request['binding']['model_sha256']:
        raise ValueError('frozen model differs from configured binding')
    for name in ('observer', 'functional', 'oracle'): inputs.update(execution_libraries(Path(execution[name])))
    capture = folder / 'capture'
    subprocess.run([sys.executable, str(Path(__file__).parents[1] / 'run_experiment.py'), execution['observer'],
        execution['model'], str(capture), '--cases', str(folder / 'cases.jsonl'), '--capture-only', '--chat', '--endpoint-only',
        '--gpu-layers', execution['gpu_layers'], '--cache-type-k', execution['cache_type'], '--cache-type-v', execution['cache_type'],
        '--max-prompt-tokens', str(execution['max_prompt_tokens']), '--context-size', str(execution['context_size']),
        '--timeout-seconds',str(execution['timeout_seconds'])], check=True,timeout=2*execution['timeout_seconds']+30)
    cached = logits(capture / 'observed.jsonl')
    if cached != logits(capture / 'disabled.jsonl'): raise ValueError('observer changes original logits')
    reference = read_reference_capture(capture, request['binding']['layer'], request['binding']['model_sha256'], fresh=True)
    if set(reference.records)!={case['scenario'] for case in cases}: raise ValueError('requested reference boundary is missing')
    if reference.manifest['architecture'] != request['binding']['architecture'] or reference.manifest['width'] != request['binding']['width']:
        raise ValueError('reference boundary differs')
    return cases, roles, source_hashes, inputs, reference, cached


def execute(folder, request, execution):
    cases, roles, source_hashes, inputs, reference, cached = capture_inputs(folder, request, execution)
    if request.get("route") == "reference_imitation":
        validate_execution(reference.manifest,execution)
        evidence = {"verification_key":verification_key(request),"binding":request["binding"],
            "reference_execution":True,"objective":"reference_imitation","semantic_verification":"model_assessed"}
        return complete_run(folder,request,execution,inputs,source_hashes,evidence)
    capture = folder / "capture"
    native = folder / 'native'; native.mkdir()
    parent = {'model': execution['model'], 'model_sha256': request['binding']['model_sha256'],
        'prior_config': {'binding': request['binding']}, 'max_prompt_tokens': execution['max_prompt_tokens']}
    manifest = write_state_probes(native, parent, reference, cases, execution['response_tokens'])
    command = [execution['functional'], '-m', execution['model'], '-t', '8', '-c', str(execution['context_size']),
        '-ngl', execution['gpu_layers'], '-ctk', execution['cache_type'], '-ctv', execution['cache_type'],
        '--alc-probes', str(native / 'probes.jsonl'), '--alc-output', str(native / 'native.jsonl')]
    write(native / 'command.json', command)
    with (native / 'runtime.log').open('w') as log:
        subprocess.run(command, check=True, stdout=log, stderr=subprocess.STDOUT,timeout=execution['timeout_seconds'])
    report = summarize_material(native / 'native.jsonl', cases, cached, manifest['arm_names'], 0)
    validate_execution(report['execution'],execution)
    validate_response_contracts(report,cases)
    observed=report['execution']['probe_manifest']
    if any(observed[name]!=expected for name,expected in (
            ('model_sha256',request['binding']['model_sha256']),('architecture',request['binding']['architecture']),
            ('width',request['binding']['width']),('patch_layer',request['binding']['layer']+1),
            ('response_tokens',execution['response_tokens']))):
        raise ValueError('native verification probe binding differs')
    write(native / 'report.json', report)
    protocol = {'verifier_binary': execution['oracle'], 'links': [{'roles': roles, 'verifier': request['verifier'],
                'verifier_sha256': request['verifier_sha256']}]}
    receipts = scores(folder, protocol, report,timeout=execution['timeout_seconds'])
    evidence = {'verification_key': verification_key(request), 'binding': request['binding'], 'reference_execution': True,
                'roles': {role: receipts[scenario] for role, scenario in roles.items()}}
    return complete_run(folder,request,execution,inputs,source_hashes,evidence)


def complete_run(folder, request, execution, inputs, source_hashes, evidence):
    verify_bindings(inputs); verify_sources(source_hashes)
    artifacts = {str(p.relative_to(folder)): digest(p) for p in folder.rglob('*')
                 if p.is_file() and 'sources' not in p.relative_to(folder).parts}
    write(folder / 'verification.json', {'schema': 'alc-frozen-qualification-run.v1', 'verification_key': verification_key(request),
        'execution_identity': execution_identity(execution),
        'origin':{name:request.get(name,'unknown' if name=='source_class' else None) for name in ('source_ref','scope','candidate_key','task_key','family','source_class','producer_split','objective')},
        'sources': source_hashes, 'input_bindings': inputs,
        'artifacts': artifacts, 'evidence': evidence})
    return verify_run(folder, request, execution)
