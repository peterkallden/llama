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
