import importlib.util
import json
from pathlib import Path
import tempfile

spec=importlib.util.spec_from_file_location('fixtures',Path(__file__).with_name('kv-functional-data.py'))
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
with tempfile.TemporaryDirectory() as folder:
    module.generate(folder)
    manifest=json.loads((Path(folder)/'kv-functional-manifest.json').read_text())
    ids=[]
    for split in ['development','evaluation']:
        rows=[r for r in map(json.loads,(Path(folder)/manifest['splits'][split]['file']).read_text().splitlines()) if r['task_type']=='object_location']
        assert len(rows)==9
        assert {r['id'] for r in rows}==set(manifest['splits'][split]['cases'])
        for family in {r['family'] for r in rows}:
            group=[r for r in rows if r['family']==family]
            assert {r['operation'] for r in group}=={'retrieval','update','distractor'}
            for row in group:
                assert row['user'].count(row['update_text'])==1
                assert row['expected']!=row['incorrect']
        ids.extend(r['id'] for r in rows)
    assert len(ids)==len(set(ids))

import contextlib
import io
import itertools
analysis_spec=importlib.util.spec_from_file_location('analysis',Path(__file__).with_name('kv-functional-analysis.py'))
analysis=importlib.util.module_from_spec(analysis_spec);analysis_spec.loader.exec_module(analysis)
with tempfile.TemporaryDirectory() as folder:
    module.generate(folder);root=Path(folder)
    manifest=json.loads((root/'kv-functional-manifest.json').read_text())
    records=[]
    for case,pair,layer in itertools.product(manifest['splits']['evaluation']['cases'],manifest['pairs'],manifest['cache_layers']):
        score=dict(margin=0,expected_logprobs=[-.1,-.2],incorrect_logprobs=[-.1,-.2])
        arms=[dict(arm=name,score=score,removed_margin_effect=0,removed_fraction=None) for name in ['restore_k','restore_v','restore_both','identity']]
        records.append(dict(event='kv_functional_trace',case_id=case,source=pair[0],destination=pair[1],cache_layer=layer,
            position=3,first_suffix_position=4,baseline=score,full=score,recirculation_gain=0,arms=arms,
            key_change=dict(relative_delta=0),value_change=dict(relative_delta=0),restored_before_suffix=True,identity_checked=True,elapsed_pair_wall_us=100))
    trace=root/'trace';trace.write_text(''.join(json.dumps(r)+'\n' for r in records))
    args=(trace,root/'kv-functional-manifest.json',root/'kv-functional-evaluation.jsonl','evaluation',root/'reports')
    with contextlib.redirect_stdout(io.StringIO()):analysis.analyze(*args)
    report=json.loads((root/'reports/evaluation-report.json').read_text())
    assert report['records']==54
    assert all(all(v is None for v in row['removed_fractions'].values()) for row in report['per_case'])
    trace.write_text(''.join(json.dumps(r)+'\n' for r in records[:-1]))
    try:analysis.analyze(*args)
    except ValueError:pass
    else:raise AssertionError('partial experiment accepted')
