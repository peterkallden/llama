"""Report original-answer preservation and external task correctness from saved outputs."""
import argparse
import json
from pathlib import Path
from artifacts.provenance import digest, write
from evaluation.records import verified_report
from evaluation.answers import audit_cases
from calibration_cases import verify


def audit(study):
    protocol = json.loads((study/'protocol.json').read_text())
    cases_path = study/'evaluation-cases.jsonl'
    if digest(cases_path) != protocol['cases']['evaluation']:
        raise ValueError('case binding changed')
    cases = {c['scenario']: c for c in map(json.loads,cases_path.read_text().splitlines())}
    return {'schema':'alc-downstream-answer-audit.v1','protocol_sha256':digest(study/'protocol.json'),
        'evidence':'step0 A/B choices scored from recorded logits; answer text is the selected offered alternative, not a free-generated completion',
        'native_model_executions':0,
        'models':{key:audit_cases(verified_report(study/f'evaluation-{key}',protocol),cases,verify) for key in protocol['scopes']}}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('study',type=Path);parser.add_argument('output',type=Path)
    args = parser.parse_args()
    if args.output.exists():raise FileExistsError('refusing to overwrite an existing report')
    write(args.output,audit(args.study))
