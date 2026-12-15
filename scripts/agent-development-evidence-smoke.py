#!/usr/bin/env python3
"""Exercise bounded capture with exact real native core/executable bytes.

GDB generates the fixture core under its own inferior. This deliberately does
not depend on kernel core_pattern, and does not change host crash settings.
"""
import argparse
import sys
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from agent_development_evidence import capture

parser = argparse.ArgumentParser()
parser.add_argument('--output')
args = parser.parse_args()
if sys.platform != 'linux' or not shutil.which('gdb') or not shutil.which('cc'):
    raise SystemExit(77)
root = Path(args.output) if args.output else Path(tempfile.mkdtemp(prefix='agent-crash-evidence-'))
root.mkdir(parents=True, exist_ok=True, mode=0o700)
root.chmod(0o700)
work = root / 'execution'
work.mkdir()
(work / 'main.c').write_text('int main(void) { volatile int *p = 0; *p = 1; return 0; }\n')
subprocess.run(['cc', '-g', '-O0', str(work / 'main.c'), '-o', str(work / 'fixture')], check=True, timeout=30)
result = subprocess.run(['gdb', '--batch', '--nx', '-iex', 'set auto-load off',
                         '-ex', 'set disable-randomization off', '-ex', 'run',
                         '-ex', 'generate-core-file ' + str(work / 'core'), str(work / 'fixture')],
                        capture_output=True, text=True, timeout=30)
(root / 'gdb.txt').write_text(result.stdout + result.stderr)
if not (work / 'core').is_file():
    raise RuntimeError('GDB could not generate fixture core: ' + result.stderr)
(work / 'test.log').write_text(result.stdout)
artifacts = root / 'artifacts'
report = capture(work, artifacts)
assert report['crash_bundles'], report
bundle = json.loads((artifacts / report['crash_bundles'][0]).read_text())
for role in ('executable', 'dump'):
    item = bundle[role]
    assert item['sha256'] == 'sha256:' + hashlib.sha256((artifacts / item['name']).read_bytes()).hexdigest()
assert (artifacts / bundle['executable']['name']).read_bytes() == (work / 'fixture').read_bytes()
assert (artifacts / bundle['dump']['name']).read_bytes() == (work / 'core').read_bytes()
# Capture must not choose a current/rebuilt binary outside the execution tree.
(work / 'fixture').unlink()
missing = capture(work, root / 'missing-binary')
assert not missing['crash_bundles'], missing
# Existing files, not a filename guess, determine whether a core is usable.
empty = root / 'empty'
empty.mkdir()
(empty / 'core').write_text('not a core file')
assert not capture(empty, root / 'invalid-core')['crash_bundles']
(root / 'capture.json').write_text(json.dumps(report, indent=2))
print(json.dumps({'status': 'passed', 'report': str(root / 'capture.json'), 'bundles': len(report['crash_bundles'])}))
