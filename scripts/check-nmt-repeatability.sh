#!/usr/bin/env bash
set -euo pipefail
umask 077
[[ $# = 1 ]] || { echo 'Usage: check-nmt-repeatability.sh /path/to/uft_benchmark' >&2; exit 2; }
bench=$(realpath -- "$1")
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
# Only project-authored, non-sensitive fixture text. No extra model downloads.
# Fresh process per run. Record CPU identity and library versions, not user data.
LC_ALL=C lscpu | grep -E '^(Architecture|Vendor ID|Model name):' || true
if command -v dpkg-query >/dev/null; then
    dpkg-query -W libdnnl3 libsentencepiece0 2>/dev/null || true
fi
sha256sum "$root/benchmarks/smoke.en.txt" "$root/benchmarks/smoke.id.txt"
run(){
    local label=$1 threads=$2
    shift 2
    env -u CT2_FORCE_CPU_ISA -u ONEDNN_MAX_CPU_ISA -u DNNL_MAX_CPU_ISA "$@" "$bench" --accept-model-terms nmt en id \
        "$root/benchmarks/smoke.en.txt" "$root/benchmarks/smoke.id.txt" \
        "$threads" Q4_K_M 0 nllb --fingerprint > "$tmp/$label"
    grep -E '^(output_sha256|primary_chrf2|failed|threads|warm_median_request_ms)=' "$tmp/$label" | sed "s/^/$label /"
}
run default_a 2
run default_b 2
run single_thread 1
# Explicit ISA limit is diagnostic only, never a new production default.
# CT2_FORCE_CPU_ISA does not control oneDNN; cap both independently.
run avx2_a 2 CT2_FORCE_CPU_ISA=AVX2 ONEDNN_MAX_CPU_ISA=AVX2 DNNL_MAX_CPU_ISA=AVX2
run avx2_b 2 CT2_FORCE_CPU_ISA=AVX2 ONEDNN_MAX_CPU_ISA=AVX2 DNNL_MAX_CPU_ISA=AVX2
fingerprint(){ grep '^output_sha256=' "$tmp/$1"; }
compare(){
    local a=$1 b=$2
    if [[ $(fingerprint "$a") = "$(fingerprint "$b")" ]]; then
        printf 'repeatability_%s_vs_%s=match\n' "$a" "$b"
    else
        printf 'repeatability_%s_vs_%s=different\n' "$a" "$b"
    fi
}
compare default_a default_b
compare default_a single_thread
compare default_a avx2_a
compare avx2_a avx2_b
# Variation is reported, not concealed or misclassified as a compile failure.
