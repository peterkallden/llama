"""Merge immutable import snapshots into one shared source-material pool.

Snapshot hashes identify receipts, not examples. A catalogue refresh must not
multiply training evidence or erase a previously captured context on expiry.
This module performs no training admission, partition assignment or activation.
"""
from copy import deepcopy
import json
from pathlib import Path
from .learning_material import key, merge_records
from .provenance import digest


def load_import(root, max_rows, max_bytes):
    root = Path(root).resolve()
    manifest_path = root / 'manifest.json'
    material_path = root / 'material.jsonl'
    if manifest_path.stat().st_size > max_bytes or material_path.stat().st_size > max_bytes:
        raise ValueError('previous import byte limit exceeded')
    manifest = json.loads(manifest_path.read_text())
    if (manifest.get('schema') != 'alc-learning-material-import.v1' or
            manifest.get('material_sha256') != digest(material_path) or
            manifest.get('alc_topology') != 'single_shared'):
        raise ValueError('previous import identity mismatch')
    rows = [json.loads(line) for line in material_path.read_text().splitlines() if line.strip()]
    for row in rows:
        if row['source_id'].startswith('resources:') and not row.get('source_catalogue'):
            catalogues = {r['path'] for r in manifest['source_receipts'] if r['source_id'] == row['source_id']}
            if len(catalogues) != 1:
                raise ValueError('previous resource catalogue lineage is ambiguous')
            row['source_catalogue'] = next(iter(catalogues))
    if len(rows) > max_rows:
        raise ValueError('previous import row limit exceeded')
    receipt = {'path': str(root), 'manifest_sha256': digest(manifest_path),
               'material_sha256': digest(material_path)}
    return rows, receipt


def refresh_records(batches, max_rows):
    """Union source observations, retaining validated payloads and producer splits."""
    records = {}
    for batch in batches:
        for original in batch:
            row = deepcopy(original)
            # Namespace is source lineage here, never a learner/group partition.
            # Offline bundle identities already bind their immutable producer content.
            stable = (key([row['source_catalogue'], row['kind'], row['source_ref'], row['scope']])
                      if row['source_id'].startswith('resources:') else row['id'])
            row['id'] = stable
            origins = set(row.get('source_observations', [row['source_id']]))
            old = records.get(stable)
            if old:
                for field in ('kind', 'source_ref', 'scope', 'split'):
                    if old[field] != row[field]:
                        raise ValueError('conflicting immutable material across refreshes: ' + field)
                # A failed resource read carries no payload/identity claim. It
                # cannot contradict (or replace) previously cached immutable data.
                if old['source_payload'] and row['source_payload']:
                    for field in ('source_payload', 'model_identity'):
                        if old[field] != row[field]:
                            raise ValueError('conflicting immutable material across refreshes: ' + field)
                origins.update(old['source_observations'])
                if old.get('contexts') and row.get('contexts'):
                    for role in old['contexts'].keys() & row['contexts'].keys():
                        if old['contexts'][role] != row['contexts'][role]:
                            raise ValueError('conflicting referenced context across refreshes')
                if old.get('verifier') and row.get('verifier') and old['verifier'] != row['verifier']:
                    raise ValueError('conflicting verifier across refreshes')
                # Pending failures also retain their immutable contexts for a
                # future repair. Missing/expired reads must not erase history;
                # preserving a context does not remove current admission issues.
                if old.get('contexts'):
                    row['contexts'] = {**deepcopy(old['contexts']), **row.get('contexts', {})}
                if old.get('verifier') and not row.get('verifier'):
                    row['verifier'] = deepcopy(old['verifier'])
                # Contexts/verifier may arrive later; expiry cannot erase a complete cache.
                if ((old['available_for_study'] and not row['available_for_study']) or
                        (old['source_payload'] and not row['source_payload'])):
                    row = deepcopy(old)
            row['source_observations'] = sorted(origins)
            records[stable] = row
            if len(records) > max_rows:
                raise ValueError('combined refresh row limit exceeded')
    return merge_records(list(records.values()))
