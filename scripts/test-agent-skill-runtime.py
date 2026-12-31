#!/usr/bin/env python3
"""Opt-in real Podman/MCP skill smoke; --model-smoke also exercises delegate_task.

Supply credentials through the normal environment. All state and traces stay in
the requested output directory. Never run this against the production database.
"""
import argparse,json,os,pathlib,secrets,socket,subprocess,time,urllib.request,shutil
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument("--build",type=pathlib.Path,required=True)
parser.add_argument("--model-config",type=pathlib.Path,required=True)
parser.add_argument("--output",type=pathlib.Path,required=True)
parser.add_argument("--image",default="localhost/llama-agent-dev:execution-evidence")
parser.add_argument("--model-smoke",action="store_true")
parser.add_argument("--reuse-output",action="store_true",help="Restart an existing isolated fixture to verify cached descriptions.")
options=parser.parse_args()
build=options.build.resolve()
root=options.output.resolve()
if options.reuse_output:
 previous=json.loads((root/'config.json').read_text())
 assert previous['skills']['directories']==[{'id':'external','path':str(root/'skills'),'level':'project','namespace_id':'local','project_id':'smoke'}],'output is not an isolated skill fixture'
 assert all(previous['stores'][name]['path']==str(root/(name+'.cozo')) for name in ('memory','plan','data')),'output stores do not belong to this fixture'
 if (root/'daemon.log').exists():shutil.copy2(root/'daemon.log',root/('daemon-before-reuse-'+str(time.time_ns())+'.log'))
root.mkdir(mode=0o700,exist_ok=options.reuse_output)
skill=root/'skills'/'script-fixture';(skill/'scripts').mkdir(parents=True,exist_ok=options.reuse_output)
(skill/'SKILL.md').write_text('---\nname: script-fixture\ndescription: Run the bundled evidence script in the configured sandbox.\n---\n1. Use skill.files to inspect bundled files and configured interpreter profiles.\n2. Run scripts/run.py using skill.script.run with the python profile.\n3. Read the generated JSON artifact using resource.read and report the observed script result.\n' + '<!-- Long embedding regression: ' + ('reference ' * 768) + '-->\n')
(skill/'scripts'/'run.py').write_text('''import hashlib,json,os,pathlib,sys,time
mode=sys.argv[1] if len(sys.argv)>1 else 'success'
if mode=='fail':
 print('intentional failure',file=sys.stderr);sys.exit(7)
if mode=='timeout':
 print('before timeout',flush=True);time.sleep(30)
readonly=False
try:pathlib.Path('/workspace/source/changed.txt').write_text('changed')
except OSError:readonly=True
result={'arguments':sys.argv[1:],'source_readonly':readonly,'host_secret_absent':'SKILL_HOST_SENTINEL' not in os.environ,'input_sha256':hashlib.sha256(pathlib.Path('/workspace/source/__inputs/0').read_bytes()).hexdigest() if pathlib.Path('/workspace/source/__inputs/0').exists() else None}
pathlib.Path('/workspace/artifacts/result.json').write_text(json.dumps(result))
print(json.dumps(result))
''')
source=json.loads(options.model_config.read_text())
with socket.socket() as sock:sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
config={'schema_version':1,'model':source['model'],'models':source['models'],
 'runtime':{'context_size':32768,'n_predict':1024,'n_threads':8,'n_gpu_layers':99,'memory_learn':'off','agent_trace':True,'generation_trace':True},
 'stores':{n:{'backend':'cozo','path':str(root/(n+'.cozo'))} for n in ('memory','plan','data')},
 'resources':{'blob_backend':'fs','blob_root':str(root/'resources'),'metadata_backend':'cozo','metadata_db':str(root/'resources.cozo')},
 'skills':{'directories':[{'id':'external','path':str(root/'skills'),'level':'project','namespace_id':'local','project_id':'smoke'}]},
 'tools':{'profile':'all-configured','profiles':{'all-configured':{'allow_network':True,'allow_policy_gated_writes':True}}},
 'sandbox':{'backend':'docker','docker':{'executable':'podman','default_image':options.image,'network_mode':'none','cleanup':True},'workspace':{'root':str(root/'workspaces')},
 'classes':{'skill-script':{'timeout_ms':3000,'cpu_count':2,'memory_bytes':2147483648,'process_count':256,'max_output_bytes':65536,'max_input_resource_bytes':33554432,'network':'none','filesystem':'artifact_write','allow_artifacts':True}},
 'script_profiles':{'python':{'program':'python3','arguments':['-B'],'execution_class':'skill-script'}}},
 'jsonl':{'unix_socket':{'enabled':True,'path':str(root/'agent.sock'),'mode':384}},
 'mcp':{'inbound':{'enabled':True,'listen':'127.0.0.1','port':port,'path':'/mcp','agent_tools':True,'tokens':[{'id':'skill-smoke','token_env':'LLAMA_SKILL_SMOKE_TOKEN','namespace':'local','project':'smoke','audience':'agent','tool_profile':'all-configured','allow_writes':True}]}}}
config['runtime'].update({'max_reflection_rounds':2,'max_plan_revisions':3,'max_continuations':20})
config['mcp']['inbound']['tokens'] += [{'id':'readonly','token_env':'LLAMA_SKILL_READONLY_TOKEN','namespace':'local','project':'smoke','audience':'agent','tool_profile':'all-configured','allow_writes':False},{'id':'outside','token_env':'LLAMA_SKILL_OUTSIDE_TOKEN','namespace':'local','project':'outside','audience':'agent','tool_profile':'all-configured','allow_writes':True}]
path=root/'config.json';path.write_text(json.dumps(config));env=os.environ.copy();env['LLAMA_SKILL_SMOKE_TOKEN']=secrets.token_hex(32);env['LLAMA_SKILL_READONLY_TOKEN']=secrets.token_hex(32);env['LLAMA_SKILL_OUTSIDE_TOKEN']=secrets.token_hex(32);env['SKILL_HOST_SENTINEL']='synthetic-not-a-credential';env['LLAMA_CACHE']=str(root/'cache');env['LD_LIBRARY_PATH']=str(build/'bin')
def rpc(method,params,token=None):
 params=dict(params);params['_meta']={'io.modelcontextprotocol/protocolVersion':'2026-07-28','io.modelcontextprotocol/clientCapabilities':{'extensions':{'io.modelcontextprotocol/skills':{}}}}
 headers={'Authorization':'Bearer '+(token or env['LLAMA_SKILL_SMOKE_TOKEN']),'Content-Type':'application/json','Accept':'application/json, text/event-stream','MCP-Protocol-Version':'2026-07-28','Mcp-Method':method}
 if method=='resources/read':headers['Mcp-Name']=params['uri']
 if method=='tools/call':headers['Mcp-Name']=params['name']
 request=urllib.request.Request('http://127.0.0.1:'+str(port)+'/mcp',json.dumps({'jsonrpc':'2.0','id':1,'method':method,'params':params}).encode(),headers)
 return json.load(urllib.request.urlopen(request,timeout=90))
with (root/'daemon.log').open('w') as log:
 process=subprocess.Popen([str(build/'bin/llama-agent-daemon'),'--config',str(path)],stdin=subprocess.DEVNULL,stdout=log,stderr=log,env=env)
 try:
  for attempt in range(120):
   if process.poll() is not None:raise RuntimeError('daemon startup failed; see '+str(root))
   try:listing=rpc('skills/list',{});break
   except Exception:time.sleep(.25)
  else:raise RuntimeError('daemon not ready '+str(root))
  (root/'skills.json').write_text(json.dumps(listing,indent=2))
  tools=rpc('tools/list',{});(root/'tools.json').write_text(json.dumps(tools,indent=2))
  names=[t['name'] for t in tools.get('result',{}).get('tools',[])];print('ROOT',root,flush=True);print('SKILL_TOOLS',[n for n in names if 'skill' in n],flush=True)
  manifest=listing['result']['skills'][0];read=rpc('resources/read',{'uri':manifest['uri']});(root/'manifest.json').write_text(json.dumps(read,indent=2))
  text=read['result']['contents'][0]['text']
  steps=text.split('## Steps',1)[1].split('## Imported files',1)[0]
  assert sum(line.startswith('- ') for line in steps.splitlines())>=3,'numbered skill actions collapsed into a generic step'
  import re
  match=re.search(r'skill_version[^\n]*',text);print('VERSION_LINE',match.group(0) if match else text[:1000],flush=True)
  revision=re.search(r'skill_version`: `([^`]+)',text).group(1)
  if options.reuse_output:
   trace=(root/'daemon.log').read_text()
   assert 'agent skill description: reused source=' in trace and 'agent skill description: generated source=' not in trace,'unchanged restart regenerated its blueprint'
  if options.model_smoke:
   delegated=rpc('tools/call',{'name':'delegate_task','arguments':{'blueprint_ref':'external:script-fixture','task':'Run scripts/run.py with the python profile and argument success. Read the resulting JSON artifact using resource.read and report source_readonly and host_secret_absent. Use the imported method and actual sandbox execution.','thinking_mode':'reflective','max_tool_rounds':8,'max_reflection_rounds':2,'max_plan_revisions':3}})
   (root/'delegated.json').write_text(json.dumps(delegated,indent=2))
   assert not delegated['result'].get('isError',False),delegated
   assert 'skill.script.run' in delegated['result']['structuredContent']['turn_summary']['tools_used'],delegated
   (root/'delegated.json').write_text(json.dumps(delegated,indent=2));print('DELEGATED',json.dumps(delegated)[:2500],flush=True)
  responses={}
  for identity in ('READONLY','OUTSIDE'):
   denied=rpc('tools/call',{'name':'skill.script.run','arguments':{'skill_version':revision,'path':'scripts/run.py','profile':'python'}},env['LLAMA_SKILL_'+identity+'_TOKEN'])
   assert 'error' in denied or denied.get('result',{}).get('isError',False),denied
   responses[identity.lower()]=denied
  for name,args in [('skill.files',{'skill_version':revision}),('skill.file.open',{'skill_version':revision,'path':'scripts/run.py'})]:
   responses[name]=rpc('tools/call',{'name':name,'arguments':args})
  for mode in ('success','fail','timeout'):
   response=rpc('tools/call',{'name':'skill.script.run','arguments':{'skill_version':revision,'path':'scripts/run.py','profile':'python','arguments':[mode,'literal; echo value'],'resource_refs':[responses['skill.file.open']['result']['structuredContent']['result']['resource_ref']]}})
   responses[mode]=response
   (root/'responses.json').write_text(json.dumps(responses,indent=2))
   print('CASE',mode,json.dumps(response)[:1800],flush=True)
  success=responses['success']['result']['structuredContent']['result']
  failed=responses['fail']['result']['structuredContent']['result']
  timeout=responses['timeout']['result']['structuredContent']['result']
  assert success['status']=='completed' and success['exit_code']==0
  assert failed['status']=='failed' and failed['exit_code']==7 and failed['output_resources']
  assert timeout['status']=='timed_out' and timeout['output_resources']
  artifact=rpc('tools/call',{'name':'resource.read','arguments':{'uri':success['artifacts'][0]['uri']}})
  payload=json.loads(artifact['result']['structuredContent']['result']['content'])
  assert payload['input_sha256']==responses['skill.file.open']['result']['structuredContent']['result']['sha256']
  assert payload['source_readonly'] and payload['host_secret_absent'] and payload['arguments']==['success','literal; echo value']
  (root/'artifact-read.json').write_text(json.dumps(artifact,indent=2))
  print('ARTIFACT',json.dumps(artifact)[:1500],flush=True)
  (root/'result.json').write_text(json.dumps({'passed':True,'root':str(root),'revision':revision,'exit7_retained':True,'timeout_retained':True,'model_smoke':options.model_smoke,'reused_output':options.reuse_output,'literal_arguments':True,'readonly_source':True,'input_sha256_verified':True,'readonly_token_denied':True,'cross_project_denied':True}))
 finally:
  process.terminate()
  try:process.wait(timeout=20)
  except subprocess.TimeoutExpired:process.kill();process.wait()
