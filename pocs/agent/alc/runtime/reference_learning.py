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
