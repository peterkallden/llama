"""Read-only ledger/offline inventory. Counts never certify natural repair pairs."""
import argparse
from collections import Counter
import json
from pathlib import Path
from artifacts.provenance import digest,write,snapshot_sources
from runtime.material_sources import CozoSnapshot,offline_bundle


def audit(roots,library,output,max_databases=512,max_rows=10000):
    roots=[Path(r).resolve() for r in roots]
    if not roots or any(not r.is_dir() for r in roots):raise ValueError('existing explicit source roots required')
    output=Path(output);output.mkdir(parents=True,exist_ok=False)
    paths=sorted({p.resolve() for r in roots for p in r.rglob('*.cozo')})
    if len(paths)>max_databases:raise ValueError('source database limit exceeded')
    entries=[];totals=Counter();lifecycle=Counter();candidate_status=Counter();truncated=False
    for index,path in enumerate(paths):
        entry={'source':str(path),'relations':{},'snapshot':f'snapshots/{index}.sqlite'}
        target=output/entry['snapshot'];target.parent.mkdir(exist_ok=True)
        try:
            db=CozoSnapshot(path,target,library)
            try:
                entry['snapshot_sha256']=digest(target)
                for name in db.relation_names():
                    if not any(k in name for k in ('learning','adaptation','assessment','flydelta')):continue
                    data=db.relation_rows(name,max_rows);rows=data['rows'][:max_rows];limited=len(data['rows'])>max_rows
                    truncated=truncated or limited;totals[name]+=len(rows)
                    entry['relations'][name]={'rows':len(rows),'truncated':limited}
                    if name=='agent_learning_lifecycle':
                        for values in rows:
                            row=dict(zip(data['headers'],values));lifecycle[str(row.get('kind'))+':'+str(row.get('status'))]+=1
                            if row.get('kind')=='candidate':candidate_status[str(row.get('status'))]+=1
            finally:db.close()
        except (ValueError,OSError) as exc:entry['error']=str(exc)
        entries.append(entry)
    bundles=[]
    for path in sorted({p.parent for r in roots for p in r.rglob('corpus-manifest.json')}):
        entry={'source':str(path)}
        try:
            manifest,rows,bindings=offline_bundle(path,max_rows=max_rows)
            entry.update(objective=manifest['objective'],rows=len(rows),input_bindings=bindings)
        except (ValueError,OSError) as exc:entry['error']=str(exc)
        bundles.append(entry)
    result={'schema':'alc-learning-source-audit.v1','roots':[str(r) for r in roots],'library_sha256':digest(library),
        'sources':snapshot_sources(output),'databases':entries,'offline_bundles':bundles,'row_totals':dict(totals),
        'lifecycle_counts':dict(lifecycle),'candidate_status_counts':dict(candidate_status),'truncated':truncated,
        'errors':sum('error'in e for e in [*entries,*bundles]),
        'qualification':'inventory only; counts/scopes/filenames do not prove natural origin, repair correctness or training admission',
        'model_execution':False,'original_stores_modified':False,'production_eligible':False}
    write(output/'audit.json',result)
    return result


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('output',type=Path)
    parser.add_argument('--root',type=Path,action='append',required=True);parser.add_argument('--cozo-library',type=Path,required=True)
    args=parser.parse_args();result=audit(args.root,args.cozo_library,args.output)
    print(json.dumps({k:result[k] for k in ('row_totals','lifecycle_counts','candidate_status_counts','errors','truncated')},indent=2))
