#!/usr/bin/env bash
set -euo pipefail
umask 077
# Explicit opt-in. Never executed by the application itself.
if [[ $# != 1 || $1 != --accept-noncommercial-license ]]; then
  echo "Read https://huggingface.co/facebook/nllb-200-distilled-600M (CC BY-NC 4.0), then pass --accept-noncommercial-license." >&2
  exit 2
fi
: "${HOME:?HOME is required}"
[[ "$HOME" = /* && -d "$HOME" ]] || exit 2
root="$HOME/.UndefinedFantasticTranslation"
for dir in "$root" "$root/Models" "$root/Models/NMT"; do
  if [[ ! -e "$dir" && ! -L "$dir" ]]; then mkdir -m 700 -- "$dir"; fi
  [[ -d "$dir" && ! -L "$dir" && -O "$dir" && $(stat -c '%a' -- "$dir") = 700 ]] || {
    echo "Unsafe model storage directory: $dir" >&2; exit 1;
  }
done
dest="$root/Models/NMT/nllb-200-distilled-600M-ct2-int8"
[[ ! -e "$dest" && ! -L "$dest" ]] || { echo "Model directory already exists; will not overwrite it." >&2; exit 1; }
stage=$(mktemp -d "$root/Models/NMT/.download.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
base=https://huggingface.co/osa911/nllb-200-distilled-600M-ct2-int8/resolve/46858753dbaf8eb5e21bb6f0037c3b90851e090a
while read -r digest name; do
  curl --fail --location --proto '=https' --proto-redir '=https' --retry 3 --output "$stage/$name" "$base/$name"
  printf '%s  %s\n' "$digest" "$name" | (cd "$stage" && sha256sum -c -)
done <<'HASHES'
ca3362e6e81906c0cf9c33bd6917674222c71d69617d0afb18507ce0b6c2e2e8 model.bin
14bb8dfb35c0ffdea7bc01e56cea38b9e3d5efcdcb9c251d6b40538e1aab555a sentencepiece.bpe.model
af53bfd0e6f726209e7325e45b87ab3b14e5856f7d42d7b9be91de3287c45267 shared_vocabulary.json
8f6496adfc930cbfecbe8281112197705c488fab47d34b4829b06d7f478909af config.json
HASHES
# GNU mv -T -n avoids overwriting another installation; verify it moved.
mv -T -n -- "$stage" "$dest"
[[ ! -e "$stage" ]] || { echo "Concurrent installation detected." >&2; exit 1; }
echo "Installed verified experimental NLLB model at $dest"
