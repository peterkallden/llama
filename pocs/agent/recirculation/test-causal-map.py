import json
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as root:
    root=Path(root)
    trace=root/'trace.jsonl'
    trace.write_text(''.join(json.dumps(dict(event='causal_localization',layer=l,position=10,restoration_gain=g))+'\n' for l,g in [(2,0.9),(7,0.1),(14,0.2)]))
    subprocess.run([sys.executable,str(Path(__file__).with_name('causal-map.py')),str(trace),str(root/'selection.json'),str(root/'map.svg')],check=True,stdout=subprocess.DEVNULL)
    result=json.loads((root/'selection.json').read_text())
    assert result['source']==14
    assert result['destination']==2
    assert result['holdout_used'] is False
    assert '<svg' in (root/'map.svg').read_text()

with tempfile.TemporaryDirectory() as folder:
    root=Path(folder)
    import hashlib
    cases=root/'cases';cases.write_text('fixture')
    manifest=dict(cases=['one'],sources=[7,11,14],destinations=[2,4,6],anchors=['update_end','answer'],case_sha256=hashlib.sha256(cases.read_bytes()).hexdigest())
    (root/'manifest').write_text(json.dumps(manifest))
    rows=[]
    for s in manifest['sources']:
        for d in manifest['destinations']:
            for anchor in manifest['anchors']:
                rows.append(dict(event='transfer_map',position=10,window_end=12,case_id='one',source=s,destination=d,anchor=anchor,identity_checked=True,norm_matched=True,
                    baseline=dict(margin=1,expected_logprobs=[-.1,-.2],incorrect_logprobs=[-.2,-.3]),direct=dict(margin=1.2,relative_patch_norm=.03,observation_change_norm=.1),control=dict(margin=1.1),total_wall_us=10))
    trace=root/'trace';trace.write_text(''.join(json.dumps(r)+'\n' for r in rows))
    command=[sys.executable,str(Path(__file__).with_name('transfer-analysis.py')),str(trace),str(root/'manifest'),str(cases),str(root/'report')]
    subprocess.run(command,check=True,stdout=subprocess.DEVNULL)
    report=json.loads((root/'report/report.json').read_text())
    assert report['cells']==18
    assert all(abs(r['mean_specific_gain']-.1)<1e-12 for r in report['configurations'])
    assert all(abs(r['value'])<1e-12 for r in report['paired_contrasts'])
    trace.write_text('\n'.join(trace.read_text().splitlines()[:-1])+'\n')
    assert subprocess.run(command,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL).returncode!=0
