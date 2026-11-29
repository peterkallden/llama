#!/usr/bin/env bash
# Explicit bounded experiment; model smoke and independent batch stay separate.
set -euo pipefail
if [[ $# -lt 2 || $# -gt 3 || ( $# -eq 3 && "$3" != '--smoke' ) ]]; then
    echo "Usage: $0 MODEL.gguf OUTPUT_DIRECTORY [--smoke]" >&2
    exit 2
fi
study_dir=$(cd -- "$(dirname -- "$0")" && pwd)
repo_dir=$(cd -- "$study_dir/../../.." && pwd)
model=$(realpath -- "$1")
binary=$(realpath -- "${ORACLE_POC_BINARY:-$repo_dir/build-merge/bin/llama-recirculation-poc}")
mkdir -p -- "$2"
output_dir=$(cd -- "$2" && pwd)
if [[ -e "$output_dir/trace.jsonl" || -e "$output_dir/model.log" || -e "$output_dir/run-identity.json" ]]; then
    echo 'Preserve existing run evidence; use a new output directory.' >&2
    exit 2
fi
purpose=independent_diagnostic
prepare_args=()
if [[ "${3:-}" == '--smoke' ]]; then purpose=mechanical_smoke; prepare_args=(--smoke); fi
if [[ ! -d "$output_dir/frozen" ]]; then
    python3 "$study_dir/oracle-opportunity.py" prepare "$output_dir/frozen" "${prepare_args[@]}"
fi
python3 "$study_dir/oracle-opportunity.py" verify "$output_dir/frozen/manifest.json"
python3 - "$model" "$binary" "$output_dir" "$repo_dir" "$purpose" <<'PY'
import hashlib,json,pathlib,subprocess,sys,tarfile
model,binary,out,repo=map(pathlib.Path,sys.argv[1:5]);purpose=sys.argv[5]
def sha(path):
    with path.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()
m=json.loads((out/'frozen/manifest.json').read_text())
if m['purpose']!=purpose:raise ValueError('Smoke/full dataset mismatch')
model_hash=sha(model)
if model_hash!=m['model_sha256']:raise ValueError('Frozen model checksum mismatch')
(out/'run-identity.json').write_text(json.dumps(dict(model=str(model),model_sha256=model_hash,binary=str(binary),binary_sha256=sha(binary),
    manifest_sha256=sha(out/'frozen/manifest.json'),base_commit=subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD'],text=True).strip()),indent=2)+'\n')
with tarfile.open(out/'source.tar.gz','w:gz') as archive:
    for path in sorted((repo/'pocs/agent/recirculation').iterdir()):
        if path.is_file() and (path.suffix in ('.h','.cpp','.py','.sh','.md') or path.name=='CMakeLists.txt'):archive.add(path,arcname=path.name)
PY
set +e
"$binary" --model "$model" --experiment-mode oracle-preflight \
    --eval-cases-file "$output_dir/frozen/cases.jsonl" --selection-file "$output_dir/frozen/selection.json" \
    --alpha .03 --beta 1 --trace "$output_dir/preflight.jsonl" > "$output_dir/preflight.log" 2>&1
preflight_status=$?
set -e
printf '%s\n' "$preflight_status" > "$output_dir/preflight-exit-code.txt"
if [[ "$preflight_status" -ne 0 ]]; then exit "$preflight_status"; fi
set +e
"$binary" --model "$model" --experiment-mode oracle-opportunity \
    --eval-cases-file "$output_dir/frozen/cases.jsonl" --selection-file "$output_dir/frozen/selection.json" \
    --alpha .03 --beta 1 --trace "$output_dir/trace.jsonl" > "$output_dir/model.log" 2>&1
model_status=$?
set -e
printf '%s\n' "$model_status" > "$output_dir/model-exit-code.txt"
if [[ "$model_status" -ne 0 ]]; then exit "$model_status"; fi
python3 "$study_dir/oracle-opportunity.py" report "$output_dir/trace.jsonl" \
    --manifest "$output_dir/frozen/manifest.json" --output "$output_dir/report.json"
printf 'PASS: bounded oracle opportunity run and validated report\n' > "$output_dir/status.txt"
