#!/usr/bin/env bash
# Development-only. Run from the matching diagnostics artifact directory.
set -euo pipefail
umask 077
usage(){
    echo 'Usage: bash profile-target.sh [--audit-network|--llm-lifecycle] --accept-model-terms MATCHING.AppImage [--single nmt|llm|hybrid THREADS Q4_K_M|Q6_K|Q8_0 GPU_LAYERS|auto nllb|marian-en-id [--corpus SOURCE TARGET SOURCE.txt REF.txt]]' >&2
    exit 2
}
audit=0
lifecycle=0
if [[ ${1:-} == --audit-network ]]; then audit=1; shift;
elif [[ ${1:-} == --llm-lifecycle ]]; then lifecycle=1; shift; fi
[[ $# == 2 || $# == 8 || $# == 13 ]] || usage
[[ "$1" == --accept-model-terms ]] || usage
if (( lifecycle )); then
    [[ $# == 8 && "$4" == llm && "$8" == nllb ]] || usage
fi
# Network tracing is limited to one public synthetic configuration.
if (( audit )); then
    [[ $# == 8 ]] || usage
    command -v strace >/dev/null || { echo 'Install strace for the explicit network audit.' >&2; exit 2; }
fi
app=$(realpath -- "$2")
root=$(cd -- "$(dirname -- "$0")" && pwd)
bench="$root/uft_benchmark"
[[ -x "$app" && -x "$bench" && -f "$root/appimage.sha256" ]] || usage
read -r expected < "$root/appimage.sha256"
[[ "$expected" =~ ^[0-9a-f]{64}$ ]] || usage
actual=$(sha256sum < "$app")
[[ "$actual" == "$expected  -" ]] || { echo 'AppImage does not match this diagnostics bundle.' >&2; exit 2; }
src_lang=en; dst_lang=id
src_file="$root/benchmarks/smoke.en.txt"; ref_file="$root/benchmarks/smoke.id.txt"
custom=0
if [[ $# == 8 || $# == 13 ]]; then
    [[ "$3" == --single && "$4" =~ ^(nmt|llm|hybrid)$ &&
       "$5" =~ ^([1-9]|1[0-6])$ && "$6" =~ ^(Q4_K_M|Q6_K|Q8_0)$ &&
       "$7" =~ ^([0-9]|1[0-6]|auto)$ && "$8" =~ ^(nllb|marian-en-id)$ ]] || usage
    [[ "$4" != nmt || "$7" == 0 ]] || usage
    [[ "$4" != llm || "$8" == nllb ]] || usage
    if [[ $# == 13 ]]; then
        [[ "$9" == --corpus && "${10}" =~ ^(en|id|ja|de|nb|nn|zh-Hans|ko|ar|fr|es)$ &&
           "${11}" =~ ^(en|id|ja|de|nb|nn|zh-Hans|ko|ar|fr|es)$ && "${10}" != "${11}" ]] || usage
        src_lang=${10}; dst_lang=${11}; src_file=${12}; ref_file=${13}; custom=1
        # The native benchmark also opens with O_NOFOLLOW and validates all rows.
        [[ -f "$src_file" && ! -L "$src_file" && -f "$ref_file" && ! -L "$ref_file" ]] || usage
        [[ "$8" != marian-en-id || ( "$src_lang" == en && "$dst_lang" == id ) ]] || usage
        if [[ "$4" != nmt ]]; then
            [[ ! "$src_lang" =~ ^(nb|nn)$ && ! "$dst_lang" =~ ^(nb|nn)$ ]] || usage
        fi
    fi
fi
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
(cd "$tmp" && timeout 90 "$app" --appimage-extract >/dev/null)
lib="$tmp/squashfs-root/usr/lib"
[[ -d "$lib" ]] || { echo 'AppImage extraction missing libraries.' >&2; exit 1; }
LC_ALL=C lscpu | grep -E '^(Architecture|Vendor ID|Model name|CPU\(s\)):' || true
printf 'appimage_sha256=%s\n' "$expected"
printf 'benchmark_sha256=%s\n' "$(sha256sum < "$bench" | cut -d' ' -f1)"
if (( custom )); then echo 'corpus=caller_supplied_aligned_reference'; else echo 'corpus=project_synthetic_smoke'; fi
if (( audit )); then echo 'network_audit_timing_not_comparable=true'; fi
run(){
    local mode=$1 threads=$2 quant=$3 layers=$4 model=$5
    echo "=== $mode $model $src_lang->$dst_lang threads=$threads quant=$quant gpu_layers=$layers ==="
    local opts=()
    if [[ "$mode" == nmt ]] && (( ! custom )); then opts=(--fingerprint); fi
    if (( lifecycle )); then opts=(--llm-lifecycle); fi
    local limit=600
    if (( custom )); then limit=7200; fi
    local command=(env -u CT2_FORCE_CPU_ISA -u ONEDNN_MAX_CPU_ISA -u DNNL_MAX_CPU_ISA
        LD_LIBRARY_PATH="$lib" timeout "$limit" "$bench" --accept-model-terms "$mode" "$src_lang" "$dst_lang"
        "$src_file" "$ref_file" "$threads" "$quant" "$layers" "$model" "${opts[@]}")
    if (( audit )); then
        local trace="$tmp/inference.trace" rc=0
        LC_ALL=C strace -f -qq -e trace=socket,connect,sendto,sendmsg,sendmmsg -o "$trace" "${command[@]}" || rc=$?
        [[ -f "$trace" && -r "$trace" ]] || { echo 'Inference network trace unavailable.' >&2; return 1; }
        local matched=0
        grep -E 'socket\(AF_INET6?,|sa_family=AF_INET6?[,}]' "$trace" >/dev/null || matched=$?
        if (( matched == 0 )); then
            echo 'Unexpected IPv4/IPv6 socket attempt or destination during inference diagnostic.' >&2; return 1
        elif (( matched != 1 )); then
            echo 'Could not inspect inference network trace.' >&2; return 1
        fi
        (( rc == 0 )) || return "$rc"
        echo 'inference_inet_socket_destination_check=passed'
    else
        "${command[@]}"
    fi
}
if [[ $# == 8 || $# == 13 ]]; then
    run "$4" "$5" "$6" "$7" "$8"
else
    available=$(nproc)
    for threads in 1 2 4 8 16; do
        if (( threads <= available )); then run nmt "$threads" Q4_K_M 0 nllb; fi
    done
fi
