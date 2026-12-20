"""Exercise the shared FlyDelta oracle through the actual native adapter."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

spec={'semantic_kind':'dataset_operation','oracle_ref':'flydelta://oracle/dataset-operation','oracle_revision':'dataset-operation:v1',
    'oracle_policy_revision':'dataset-operation-policy:v1','expected_decision':{'operation':'aggregate','dataset':'dataset://local/sales','group_by':['region'],'measure':'amount'}}
correct={'name':'data.aggregate','arguments':{'dataset':'dataset://local/sales','group_by':['region'],'measures':[{'function':'sum','column':'amount'}]}}
wrong={'name':'statistics.describe','arguments':{'dataset':'dataset://local/sales'}}
with tempfile.TemporaryDirectory() as folder:
    root=Path(folder);source=root/'input.json';output=root/'output.json'
    source.write_text(json.dumps([{'scenario':s,'verifier':spec,'parser_valid':valid,'tool_call':call} for s,valid,call in [('correct',True,correct),('wrong',True,wrong),('syntax',False,None)]]))
    subprocess.run([sys.argv[1],str(source),str(output)],check=True)
    results=json.loads(output.read_text())
    assert all(r['known'] for r in results)
    assert [r['passed'] for r in results]==[True,False,False]
    assert results[1]['violation_code']
    output.unlink();source.write_text(json.dumps([{'verifier':{}}]))
    rejected=subprocess.run([sys.argv[1],str(source),str(output)],capture_output=True)
    assert rejected.returncode!=0 and not output.exists()
print('Native FlyDelta oracle repair checks passed')
