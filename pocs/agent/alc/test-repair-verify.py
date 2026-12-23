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
    workflow={'schema':'alc-workflow-result-contract.v1','semantic_kind':'workflow_result_requirement',
        'step_id':'describe','tool':'statistics.describe','requirement':{'schema':'analysis-result.v1',
        'profile':'statistics.describe.v1','workflow':'workflow://dataset/analysis','workflow_revision':'v4',
        'value':{'dataset':'dataset://orders','columns':['amount'],'group_by':[],
        'measures':['count','mean'],'coverage':'complete'}}}
    describe={'name':'statistics.describe','arguments':{'dataset':'dataset://orders','columns':['amount'],'group_by':[]}}
    grouped={'name':'statistics.describe','arguments':{**describe['arguments'],'group_by':['customer_id']}}
    implicit_group={'name':'statistics.describe','arguments':{'dataset':'dataset://orders','columns':['amount']}}
    workflow['executed_call']=describe
    bounded={'name':'statistics.describe','arguments':{**describe['arguments'],'max_scan_rows':1}}
    source.write_text(json.dumps([{'scenario':s,'verifier':workflow,'parser_valid':True,'tool_call':c} for s,c in [('overall',describe),('implicit-empty-group',implicit_group),('grouped',grouped),('unmatched-scan',bounded)]]))
    subprocess.run([sys.argv[1],str(source),str(output)],check=True)
    results=json.loads(output.read_text());assert [r['passed'] for r in results]==[True,True,False,False]
    # Reuse the host's exact observed alias binding for native qualification.
    alias={'name':'statistics.describe','arguments':{**describe['arguments'],'dataset':'d1'}}
    bound={**workflow,'decision_binding':{'schema':'host-tool-decision-binding.v1','model_call':alias,'execution_call':describe}}
    other={'name':'statistics.describe','arguments':{**describe['arguments'],'dataset':'d2'}}
    source.write_text(json.dumps([{'scenario':s,'verifier':bound,'parser_valid':True,'tool_call':c} for s,c in [('bound-alias',alias),('canonical',describe),('unissued-alias',other)]]))
    subprocess.run([sys.argv[1],str(source),str(output)],check=True)
    results=json.loads(output.read_text());assert [r['passed'] for r in results]==[True,True,False]
    host_model={'name':'statistics.describe','arguments':{'columns':['amount'],'group_by':[]}}
    host_bound={**workflow,'decision_binding':{'schema':'host-tool-decision-binding.v1','model_call':host_model,'execution_call':describe}}
    source.write_text(json.dumps([{'scenario':'host-owned-dataset','verifier':host_bound,'parser_valid':True,'tool_call':host_model}]))
    subprocess.run([sys.argv[1],str(source),str(output)],check=True)
    results=json.loads(output.read_text());assert results[0]['known'] and results[0]['passed']
    malformed=json.loads(json.dumps(bound));malformed['decision_binding']['execution_call']['arguments']['dataset']='dataset://unobserved'
    output.unlink();source.write_text(json.dumps([{'scenario':'forged-binding','verifier':malformed,'parser_valid':True,'tool_call':alias}]))
    rejected=subprocess.run([sys.argv[1],str(source),str(output)],capture_output=True)
    assert rejected.returncode!=0 and not output.exists()
    output.unlink(missing_ok=True);source.write_text(json.dumps([{'verifier':{}}]))
    rejected=subprocess.run([sys.argv[1],str(source),str(output)],capture_output=True)
    assert rejected.returncode!=0 and not output.exists()
print('Native FlyDelta oracle repair checks passed')
