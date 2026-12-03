#!/usr/bin/env bash
# Development-only ABI/inference check; no Docker dependency in the app.
set -euo pipefail
umask 077
[[ $# == 2 ]] || { echo 'Usage: check-debian13.sh build-dir verified-nllb-fixture' >&2; exit 2; }
build=$(realpath -- "$1")
fixture=$(realpath -- "$2")
root=$(cd -- "$(dirname -- "$0")" && pwd)
app="$build/UndefinedFantasticTranslation-preview-x86_64.AppImage"
[[ -x "$app" && -x "$build/target-diagnostics/uft_benchmark" && -d "$fixture" ]] || exit 2
tmp=$(mktemp -d)
image="uft-debian13-acceptance:local-$$"
cleanup(){ docker image rm "$image" >/dev/null 2>&1 || true; rm -rf -- "$tmp"; }
trap cleanup EXIT
# Use only runtime libraries; never copy Ubuntu host libraries into the container.
cat > "$tmp/Dockerfile" <<'DOCKERFILE'
FROM debian:13-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
    libgtk-4-1 libcurl4t64 libvulkan1 libgomp1 libstdc++6 ca-certificates util-linux \
    && rm -rf /var/lib/apt/lists/*
DOCKERFILE
docker build --pull --tag "$image" "$tmp"
docker image inspect --format 'debian13_test_image={{.Id}}' "$image"
# Package acquisition happened above; run the test with networking disabled.
# Use the runner UID/GID, no GPU devices, no privileged mode, read-only inputs.
docker run --rm --network none --cap-drop ALL --security-opt=no-new-privileges \
    --user "$(id -u):$(id -g)" \
    --mount "type=bind,src=$app,dst=/input/preview.AppImage,readonly" \
    --mount "type=bind,src=$build/target-diagnostics,dst=/diagnostics,readonly" \
    --mount "type=bind,src=$fixture,dst=/fixture,readonly" \
    --mount "type=bind,src=$root/check-packaged-startup.sh,dst=/check-startup.sh,readonly" \
    "$image" bash -euo pipefail -c '
        umask 077
        . /etc/os-release
        [[ "$ID" == debian && "$VERSION_ID" == 13 ]]
        printf "target_userspace=%s %s\n" "$ID" "$VERSION_ID"
        export HOME=/tmp/uft-home
        mkdir -m700 "$HOME"
        bash /check-startup.sh /input/preview.AppImage
        dest="$HOME/.UndefinedFantasticTranslation/Models/NMT/nllb-200-distilled-600M-ct2-int8"
        mkdir -m700 -p "$dest"
        for asset in config.json model.bin sentencepiece.bpe.model shared_vocabulary.json; do
            [[ -f "/fixture/$asset" && ! -L "/fixture/$asset" ]]
            cp -- "/fixture/$asset" "$dest/$asset"
            chmod 600 "$dest/$asset"
        done
        bash /diagnostics/profile-target.sh --accept-model-terms /input/preview.AppImage --single nmt 2 Q4_K_M 0 nllb
        echo debian13_packaged_offline_nmt=passed
    '
