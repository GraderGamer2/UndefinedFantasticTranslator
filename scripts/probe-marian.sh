#!/usr/bin/env bash
set -euo pipefail
umask 077
# Development-only: never invoked by the GUI or included in AppImage.
[[ $# = 2 && $1 = --accept-candidate-terms ]] || {
  echo "Usage: $0 --accept-candidate-terms /path/to/uft_marian_probe" >&2; exit 2;
}
probe=$(realpath -- "$2")
[[ -x "$probe" ]] || exit 2
root=$(cd -- "$(dirname -- "$0")/.." && pwd)
repo=https://huggingface.co/manancode/opus-mt-en-id-ctranslate2-android
rev=5cb634a174f7b391a2ad8c9917d21d50db3aad15
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir -m 700 "$work/model" "$work/home"
# No checkout or smudge filters; only retrieve pinned Git metadata and blobs.
export GIT_LFS_SKIP_SMUDGE=1 GIT_TERMINAL_PROMPT=0
git init -q "$work/git"
git -C "$work/git" -c protocol.file.allow=never -c protocol.ext.allow=never \
  fetch --no-tags --depth=1 "$repo" "$rev"
[[ $(git -C "$work/git" rev-parse FETCH_HEAD) = "$rev" ]] || exit 1
for name in config.json shared_vocabulary.json; do
  size=$(git -C "$work/git" cat-file -s "$rev:$name")
  [[ "$size" =~ ^[0-9]+$ && "$size" -gt 0 && "$size" -le 4194304 ]] || exit 1
  git -C "$work/git" cat-file blob "$rev:$name" > "$work/model/$name"
  [[ $(stat -c %s "$work/model/$name") = "$size" ]] || exit 1
done
# Three independently recorded publisher SHA-256 values. The exact lengths
# must come from the pinned Git LFS pointer, not rounded web-page sizes.
while read -r digest name; do
  pointer=$(git -C "$work/git" cat-file blob "$rev:$name")
  grep -Fxq 'version https://git-lfs.github.com/spec/v1' <<<"$pointer"
  grep -Fxq "oid sha256:$digest" <<<"$pointer"
  size=$(awk '$1=="size" && NF==2 {print $2}' <<<"$pointer")
  [[ "$size" =~ ^[0-9]+$ && "$size" -gt 0 && "$size" -le 104857600 ]] || exit 1
  curl --fail --location --proto '=https' --proto-redir '=https' --retry 2 \
    --connect-timeout 15 --max-time 180 --max-filesize "$size" \
    --output "$work/model/$name" "$repo/resolve/$rev/$name"
  [[ $(stat -c %s "$work/model/$name") = "$size" ]] || exit 1
  printf '%s  %s\n' "$digest" "$name" | (cd "$work/model" && sha256sum -c -)
done <<'HASHES'
2b9dc8ce6b00b40a9f1b08457fe0c8abe83b116eb88be5049d26242a41624a1b model.bin
e88300911c2c573ec5526777a1e84bae698d20925b82dcef9c7248bb0e537ed0 source.spm
2a8fefe71c7f26cb0c6aa1b9f0cc0f8d18006b20fe41c547af7f25b9c8333465 target.spm
HASHES
# Record exact metadata for review. This is a candidate manifest, not an
# automatic production catalog update. No candidate weights are published.
printf 'candidate_revision=%s\n' "$rev"
(cd "$work/model"; for name in config.json shared_vocabulary.json model.bin source.spm target.spm; do
  printf 'candidate_asset_bytes=%s %s\n' "$(stat -c %s "$name")" "$name"
  sha256sum -- "$name"
done)
HOME="$work/home" "$probe" --verified-candidate "$work/model" \
  "$root/benchmarks/smoke.en.txt" "$root/benchmarks/smoke.id.txt"
