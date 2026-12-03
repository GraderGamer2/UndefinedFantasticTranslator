#!/usr/bin/env bash
set -euo pipefail
[[ $# = 1 ]] || { echo 'Usage: check-multilingual.sh /path/to/uft_benchmark' >&2; exit 2; }
bench=$(realpath -- "$1")
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
failed=0
# Only project-authored fixtures, one process per directional pair.
# Reuse the already installed NLLB package; no downloads.
run(){
    local src=$1 dst=$2
    printf '\n=== %s to %s ===\n' "$src" "$dst"
    if ! "$bench" --accept-model-terms nmt "$src" "$dst" \
        "$root/benchmarks/smoke.$src.txt" "$root/benchmarks/smoke.$dst.txt" \
        2 Q4_K_M 0 nllb; then
        printf 'direction_%s_to_%s=failed\n' "$src" "$dst"
        failed=1
    fi
}
for lang in id ja de nb nn ar; do
    run en "$lang"
    run "$lang" en
done
exit "$failed"
