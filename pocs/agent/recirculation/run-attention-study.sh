#!/usr/bin/env bash
# Reproducible two-stage diagnostic experiment. The held-out stage consumes a
# frozen attention-only development choice; it never tunes the intervention.
set -euo pipefail
if [[ $# -lt 2 || $# -gt 3 ]]; then
    echo "Usage: $0 MODEL.gguf OUTPUT_DIRECTORY [POC_BINARY]" >&2
    exit 2
fi
study_dir=$(cd -- "$(dirname -- "$0")" && pwd)
repo_dir=$(cd -- "$study_dir/../../.." && pwd)
model=$(realpath -- "$1")
mkdir -p -- "$2"
output_dir=$(cd -- "$2" && pwd)
binary=$(realpath -- "${3:-$repo_dir/build-merge/bin/llama-recirculation-poc}")
if [[ -e "$output_dir/development.jsonl" || -e "$output_dir/evaluation.jsonl" ]]; then
    echo "Use a new output directory to preserve previous evidence." >&2
    exit 2
fi
sha256sum -- "$model" "$binary" > "$output_dir/input-sha256.txt"
git -C "$repo_dir" rev-parse HEAD > "$output_dir/revision.txt"
git -C "$repo_dir" diff > "$output_dir/tracked-worktree.patch"
python3 - "$study_dir" "$output_dir/source.tar.gz" <<'PYARCHIVE'
import pathlib
import sys
import tarfile
root = pathlib.Path(sys.argv[1])
with tarfile.open(sys.argv[2], "w:gz") as archive:
    for path in sorted(root.iterdir()):
        if path.is_file() and (path.suffix in (".h", ".cpp", ".py", ".sh", ".md") or path.name == "CMakeLists.txt"):
            archive.add(path, arcname=path.name)
    archive.add(root / "data", arcname="data")
PYARCHIVE
"$binary" --model "$model" --experiment-mode attention-observe \
    --eval-cases-file "$study_dir/data/attention-development.jsonl" --alpha 0.03 --beta 1 \
    --trace "$output_dir/development.jsonl" > "$output_dir/development.log" 2>&1
python3 "$study_dir/attention-analysis.py" select "$output_dir/development.jsonl" "$output_dir/selection.json"
"$binary" --model "$model" --experiment-mode attention-study \
    --eval-cases-file "$study_dir/data/attention-evaluation.jsonl" --selection-file "$output_dir/selection.json" \
    --alpha 0.03 --beta 1 --trace "$output_dir/evaluation.jsonl" > "$output_dir/evaluation.log" 2>&1
python3 "$study_dir/attention-analysis.py" report "$output_dir/evaluation.jsonl" "$output_dir/report.json" \
    --selection-file "$output_dir/selection.json"
echo 'PASS: development, frozen selection, evaluation and report' > "$output_dir/status.txt"
