#!/usr/bin/env bash
# Freeze the independent batch before inference; fail rather than retune or drop a case.
set -euo pipefail
if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "Usage: $0 MODEL.gguf OUTPUT_DIRECTORY [POC_BINARY]" >&2
    exit 2
fi
study_dir=$(cd -- "$(dirname -- "$0")" && pwd)
repo_dir=$(cd -- "$study_dir/../../.." && pwd)
model=$(realpath -- "$1")
binary=$(realpath -- "${3:-$repo_dir/build-merge/bin/llama-recirculation-poc}")
mkdir -p -- "$2"
output_dir=$(cd -- "$2" && pwd)
if [[ -e "$output_dir/trace.jsonl" || -e "$output_dir/model.log" || -e "$output_dir/run-identity.json" ]]; then
    echo 'Use a new directory; preserve prior inputs and evidence.' >&2
    exit 2
fi
if [[ -d "$output_dir/frozen" ]]; then
    python3 "$study_dir/retrieval-replication.py" verify "$output_dir/frozen/manifest.json"
else
    python3 "$study_dir/retrieval-replication.py" prepare "$output_dir/frozen"
fi
python3 - "$model" "$binary" "$output_dir" "$repo_dir" <<'PY'
import hashlib,json,pathlib,subprocess,sys,tarfile
model,binary,out,repo=map(pathlib.Path,sys.argv[1:])
sha=lambda p:hashlib.file_digest(p.open('rb'),'sha256').hexdigest()
manifest=json.loads((out/'frozen/manifest.json').read_text())
if sha(model)!=manifest['model_sha256']:raise ValueError('Frozen model checksum mismatch')
identity=dict(model=str(model),model_sha256=sha(model),binary=str(binary),binary_sha256=sha(binary),
              manifest_sha256=sha(out/'frozen/manifest.json'),base_commit=subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD'],text=True).strip())
(out/'run-identity.json').write_text(json.dumps(identity,indent=2)+'\n')
study=repo/'pocs/agent/recirculation'
with tarfile.open(out/'source.tar.gz','w:gz') as archive:
    for path in sorted(study.iterdir()):
        if path.is_file() and (path.suffix in ('.h','.cpp','.py','.sh','.md') or path.name=='CMakeLists.txt'):
            archive.add(path,arcname=path.name)
PY
python3 "$study_dir/retrieval-replication.py" verify "$output_dir/frozen/manifest.json"
set +e
"$binary" --model "$model" --experiment-mode attention-replication \
    --eval-cases-file "$output_dir/frozen/cases.jsonl" --selection-file "$output_dir/frozen/selection.json" \
    --alpha 0.03 --beta 1 --trace "$output_dir/trace.jsonl" > "$output_dir/model.log" 2>&1
model_status=$?
set -e
printf '%s\n' "$model_status" > "$output_dir/model-exit-code.txt"
if [[ "$model_status" -ne 0 ]]; then exit "$model_status"; fi
python3 "$study_dir/retrieval-replication.py" report "$output_dir/trace.jsonl" \
    --manifest "$output_dir/frozen/manifest.json" --output "$output_dir/report.json"
printf 'PASS: frozen 36-case replication, exit 0 and complete report\n' > "$output_dir/status.txt"
