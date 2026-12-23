"""Original-reference capture adapter for continual learning; no task answers."""
import hashlib
import json
from typing import Any
from artifacts.captures import read_reference_capture
from artifacts.provenance import digest


def observations_from_capture(root, layer, *, model_sha256=None, split='train', scenarios=None):
    before_hashes = {name:digest(root/name) for name in ('provenance.json','observed.jsonl')}
    producer = json.loads((root/'provenance.json').read_text())
    expected = producer['model_sha256'] if model_sha256 is None else model_sha256
    reference = read_reference_capture(root,layer,expected,fresh=True)
    if not reference.records:raise ValueError('capture has no requested FFN boundary')
    binding = {'model_sha256':expected,'architecture':reference.manifest['architecture'],'width':reference.manifest['width'],
               'layer':layer,'operation':'ffn_residual'}
    selected = None if scenarios is None else set(scenarios);rows: list[dict[str, Any]]=[]
    for scenario,record in reference.records.items():
        if record['row']['split'] != split or (selected is not None and scenario not in selected):continue
        identity = hashlib.sha256(f"{before_hashes['observed.jsonl']}:{layer}:{scenario}".encode()).hexdigest()
        rows.append({'id':identity,'source':{'kind':'original_reference',**binding,
            'capture_sha256':before_hashes['observed.jsonl'],'scenario':scenario},
            'before':record['row']['before'],'after':record['row']['after'],'weight':1.})
    if selected is not None and {r['source']['scenario'] for r in rows} != selected:raise ValueError('selected learning scenarios missing or in another partition')
    if not rows:raise ValueError('capture has no selected learning observations')
    if any(digest(root/name)!=sha for name,sha in before_hashes.items()):raise ValueError('reference capture changed while reading')
    return binding, rows


def prepare_qualified_references(learner, batch):
    """Use the existing original-reference queue/trainer; never publish a version."""
    from pathlib import Path
    from artifacts.provenance import verify_sources
    from runtime.qualification_reference import verify_run
    batch = Path(batch).resolve()
    manifest = json.loads((batch/'manifest.json').read_text())
    if manifest.get('schema') != 'alc-qualification-batch.v1' or digest(batch/'decisions.jsonl') != manifest['decisions_sha256']:
        raise ValueError('qualification batch identity mismatch')
    verify_sources(manifest['sources'], batch/'sources')
    decisions = [json.loads(line) for line in (batch/'decisions.jsonl').read_text().splitlines()]
    approved = {d['candidate_key'] for d in decisions if d['status']=='approved' and d['route']=='reference_imitation'}
    binding = learner.status()['config']['binding']; observations = []; validated = set()
    for decision in decisions:
        origin = decision.get('source_origin',{})
        if (decision['route'] != 'original_reference' or decision['status'] != 'approved' or
                origin.get('objective') != 'reference_imitation' or origin.get('candidate_key') not in approved or
                decision.get('capture_split') != 'train' or decision.get('producer_split') != 'train'):
            continue
        capture = Path(decision['source_capture']).resolve()
        if capture not in validated:
            folder = capture.parent
            receipt = json.loads((folder/'verification.json').read_text())
            request = json.loads((folder/'request.json').read_text())
            if request.get('route') != 'reference_imitation' or request.get('producer_split') != 'train':
                raise ValueError('reference training permission or partition differs')
            fields = ('model','observer','functional','oracle','gpu_layers','cache_type','context_size',
                      'max_prompt_tokens','response_tokens','timeout_seconds')
            execution = {name:receipt['execution_identity'][name] for name in fields}
            verify_run(folder,request,execution)
            validated.add(capture)
        captured_binding, rows = observations_from_capture(capture,binding['layer'],model_sha256=binding['model_sha256'],
            split='train',scenarios=[decision['source']['scenario']])
        if captured_binding != binding: raise ValueError('reference training model binding differs')
        observations.extend(rows)
    from learning.sideband import normalize_observation
    wanted = {normalize_observation(row,binding)['key'] for row in observations}
    queued = learner.observe(observations) if observations else 0
    version = None; pending = set()
    if wanted:
        # Recover an update prepared just before the cycle receipt was saved.
        with learner.store.locked():
            state = learner.store.state()
            pending = {row['key'] for row in state['pending']}
            prepared = []
            for name in state['versions']:
                _, candidate, _ = learner._version(state,name)
                if (candidate['parent']==state['current'] and wanted <= set(candidate['fresh_keys']) and
                        candidate['diagnostics'].get('kind')=='proximal_update'):
                    prepared.append(name)
            if len(prepared)>1: raise ValueError('ambiguous prepared reference update')
            if prepared: version = prepared[0]
    if version is None and wanted & pending: version = learner.prepare_update()
    return {'queued':queued,'prepared':version,'published':False,'activation_changed':False,
            'objective':'reference_imitation','qualification_batch':str(batch)}
