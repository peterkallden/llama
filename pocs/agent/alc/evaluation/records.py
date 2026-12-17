"""Validate saved observations against their original producer receipts."""
import json
from artifacts.provenance import digest
from .native_records import summarize

def verified_report(folder,producer):
    p=json.loads((folder/'provenance.json').read_text());report=json.loads((folder/'report.json').read_text())
    if p['status']!='complete' or p['sources']!=producer['sources'] or p['binary_sha256']!=producer['binaries']['llama-alc-functional']['sha256'] or digest(folder/'results.jsonl')!=p['results_sha256'] or digest(folder/'probes.jsonl')!=p['probes_sha256']:
        raise ValueError('native observation provenance mismatch')
    checked=summarize(folder/'results.jsonl',report['reference_tasks']);checked['probe_manifest']=report['probe_manifest']
    if any(k not in checked or checked[k]!=v for k,v in report.items()):raise ValueError('saved observation summary mismatch')
    return report
