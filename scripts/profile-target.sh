#!/usr/bin/env bash
# Development-only. Run from the matching diagnostics artifact directory.
set -euo pipefail
umask 077
usage(){
    echo 'Usage: bash profile-target.sh --accept-model-terms MATCHING.AppImage [--single nmt|llm|hybrid THREADS Q4_K_M|Q6_K|Q8_0 GPU_LAYERS nllb|marian-en-id]' >&2
    exit 2
}
[[ $# == 2 || $# == 8 ]] || usage
[[ "$1" == --accept-model-terms ]] || usage
app=$(realpath -- "$2")
root=$(cd -- "$(dirname -- "$0")" && pwd)
bench="$root/uft_benchmark"
[[ -x "$app" && -x "$bench" && -f "$root/appimage.sha256" ]] || usage
read -r expected < "$root/appimage.sha256"
[[ "$expected" =~ ^[0-9a-f]{64}$ ]] || usage
actual=$(sha256sum "$app")
[[ "$actual" == "$expected  "* ]] || { echo 'AppImage does not match this diagnostics bundle.' >&2; exit 2; }
if [[ $# == 8 ]]; then
    [[ "$3" == --single && "$4" =~ ^(nmt|llm|hybrid)$ &&
       "$5" =~ ^([1-9]|1[0-6])$ && "$6" =~ ^(Q4_K_M|Q6_K|Q8_0)$ &&
       "$7" =~ ^([0-9]|1[0-6])$ && "$8" =~ ^(nllb|marian-en-id)$ ]] || usage
    [[ "$4" != nmt || "$7" == 0 ]] || usage
    [[ "$4" != llm || "$8" == nllb ]] || usage
fi
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
(cd "$tmp" && timeout 90 "$app" --appimage-extract >/dev/null)
lib="$tmp/squashfs-root/usr/lib"
[[ -d "$lib" ]] || { echo 'AppImage extraction missing libraries.' >&2; exit 1; }
LC_ALL=C lscpu | grep -E '^(Architecture|Vendor ID|Model name|CPU\(s\)):' || true
printf 'appimage_sha256=%s\n' "$expected"
printf 'benchmark_sha256=%s\n' "$(sha256sum "$bench" | cut -d' ' -f1)"
run(){
    local mode=$1 threads=$2 quant=$3 layers=$4 model=$5
    echo "=== $mode $model threads=$threads quant=$quant gpu_layers=$layers ==="
    local opts=()
    if [[ "$mode" == nmt ]]; then opts=(--fingerprint); fi
    env -u CT2_FORCE_CPU_ISA -u ONEDNN_MAX_CPU_ISA -u DNNL_MAX_CPU_ISA \
        LD_LIBRARY_PATH="$lib" timeout 600 "$bench" --accept-model-terms "$mode" en id \
        "$root/benchmarks/smoke.en.txt" "$root/benchmarks/smoke.id.txt" \
        "$threads" "$quant" "$layers" "$model" "${opts[@]}"
}
if [[ $# == 8 ]]; then
    run "$4" "$5" "$6" "$7" "$8"
else
    available=$(nproc)
    for threads in 1 2 4 8 16; do
        if (( threads <= available )); then run nmt "$threads" Q4_K_M 0 nllb; fi
    done
fi
