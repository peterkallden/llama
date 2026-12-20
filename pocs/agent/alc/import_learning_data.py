"""Import existing offline bundles and FlyDelta resource material, without training."""
import argparse
import json
from pathlib import Path
import shutil
import tempfile
import time
from artifacts.learning_material import KINDS, offline_records, resource_record, merge_records, inventory
from artifacts.provenance import digest, snapshot_sources, verify_bindings, verify_sources, write
from artifacts.material_refresh import load_import, refresh_records
from runtime.material_sources import CozoSnapshot, ResourceReader, offline_bundle


def run(output, *, bundles=(), catalogues=(), library=None, max_rows=10000, max_bytes=64 * 1024 * 1024, previous=()):
    output = Path(output).resolve()
    if output.exists(): raise ValueError('output already exists')
    if not bundles and not catalogues: raise ValueError('at least one learning-data source is required')
    if type(max_rows) is not int or type(max_bytes) is not int or max_rows < 1 or max_bytes < 1: raise ValueError('invalid import bounds')
    if catalogues and library is None: raise ValueError('Cozo resource sources require an explicit library')
    output.parent.mkdir(parents=True, exist_ok=True)
    stage = Path(tempfile.mkdtemp(prefix='.' + output.name + '-', dir=output.parent)); now = int(time.time())
    try:
        sources = snapshot_sources(stage); records = []; receipts = []; bindings = {}
        for bundle in bundles:
            manifest, rows, bound = offline_bundle(bundle, max_bytes, max_rows)
            if len(records) + len(rows) > max_rows: raise ValueError('combined import row limit exceeded')
            source_id = 'offline:' + digest(Path(bundle) / 'corpus-manifest.json')
            records.extend(offline_records(source_id, manifest, rows)); bindings.update(bound)
            receipts.append({'source_id': source_id, 'kind': 'offline_corpus', 'path': str(Path(bundle).resolve()),
                'manifest': manifest, 'bindings': bound})
        if library is not None: bindings[str(Path(library).resolve())] = digest(library)
        for index, (catalogue, blobs) in enumerate(catalogues):
            snapshot_path = stage / f'resources-{index}.sqlite'
            snapshot = CozoSnapshot(catalogue, snapshot_path, library, max_bytes)
            try: descriptors = snapshot.resources(max_rows)
            finally: snapshot.close()
            source_id = 'resources:' + snapshot.snapshot_sha256
            reader = ResourceReader(descriptors, blobs, min(max_bytes, 4 * 1024 * 1024), now, max_bytes)
            selected = [d for d in descriptors if d['purpose'] in KINDS]
            if len(records) + len(selected) > max_rows: raise ValueError('combined import row limit exceeded')
            for descriptor in selected:
                record = resource_record(source_id, descriptor, reader)
                record['source_catalogue'] = str(Path(catalogue).resolve())
                records.append(record)
            if reader.bytes > max_bytes: raise ValueError('resource payload byte budget exceeded')
            bindings.update(reader.bindings)
            receipts.append({'source_id': source_id, 'kind': 'cozo_resource_snapshot', 'path': str(Path(catalogue).resolve()),
                'blob_root': str(Path(blobs).resolve()), 'snapshot': snapshot_path.name,
                'sqlite_backup_sha256': snapshot.snapshot_sha256, 'retained_snapshot_sha256': digest(snapshot_path), 'catalogue_records': len(descriptors),
                'selected_material_records': len(selected), 'bindings': reader.bindings})
        previous_batches = []; previous_receipts = []
        for prior in previous:
            batch, receipt = load_import(prior, max_rows, max_bytes)
            previous_batches.append(batch); previous_receipts.append(receipt)
            bindings[str(Path(prior).resolve() / 'manifest.json')] = receipt['manifest_sha256']
            bindings[str(Path(prior).resolve() / 'material.jsonl')] = receipt['material_sha256']
        records = refresh_records([*previous_batches, records], max_rows) if previous else merge_records(records)
        payload = ''.join(json.dumps(row, ensure_ascii=False, allow_nan=False) + '\n' for row in records)
        if len(payload.encode()) > max_bytes: raise ValueError('import output byte budget exceeded')
        (stage / 'material.jsonl').write_text(payload)
        summary = inventory(records)
        write(stage / 'manifest.json', {'schema': 'alc-learning-material-import.v1', 'sources': sources,
            'source_receipts': receipts, 'previous_imports': previous_receipts, 'input_bindings': bindings, 'inventory': summary,
            'material_sha256': digest(stage / 'material.jsonl'), 'import_time_unix': now,
            'limits': {'max_rows': max_rows, 'max_bytes': max_bytes},
            'training_executed': False, 'production_eligible': False,
            'alc_topology': 'single_shared', 'namespace_policy': 'provenance_only; one shared material pool',
            'contract': 'source material only; producer partitions/status retained; no FFN residual relabeling or learning admission'})
        verify_bindings(bindings); verify_sources(sources)
        if output.exists(): raise ValueError('output appeared during import')
        stage.rename(output)
        return summary
    finally:
        if stage.exists(): shutil.rmtree(stage)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--offline-bundle', action='append', type=Path, default=[])
    parser.add_argument('--resource-catalogue', action='append', nargs=2, metavar=('COZO', 'BLOB_ROOT'), default=[])
    parser.add_argument('--cozo-library', type=Path)
    parser.add_argument('--previous-import', action='append', type=Path, default=[])
    parser.add_argument('--max-rows', type=int, default=10000)
    parser.add_argument('--max-bytes', type=int, default=64 * 1024 * 1024)
    args = parser.parse_args()
    print(json.dumps(run(args.output, bundles=args.offline_bundle, catalogues=args.resource_catalogue,
        library=args.cozo_library, max_rows=args.max_rows, max_bytes=args.max_bytes, previous=args.previous_import), indent=2))
