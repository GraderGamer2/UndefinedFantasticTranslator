#!/usr/bin/env bash
# Explicit model-free packaged runtime check, no graphical session required.
set -euo pipefail
umask 077
[[ $# == 1 ]] || { echo 'Usage: check-packaged-startup.sh /path/to/trusted.AppImage' >&2; exit 2; }
app=$(realpath -- "$1")
[[ -f "$app" && -x "$app" ]] || exit 2
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir -m700 "$tmp/home"
cd "$tmp"
timeout 90 "$app" --appimage-extract >/dev/null
runner="$tmp/squashfs-root/AppRun"
[[ -x "$runner" ]]
run(){
    env -u LD_LIBRARY_PATH -u DISPLAY -u WAYLAND_DISPLAY HOME="$tmp/home" \
        timeout 30 "$runner" --check-startup
}
run
root="$tmp/home/.UndefinedFantasticTranslation"
[[ -d "$root/Models/NMT" && -f "$root/State/instance.lock" ]]
# A valid initial lock file must be private and non-linked.
chmod 0644 "$root/State/instance.lock"
status=0
run || status=$?
[[ "$status" == 4 ]] || { echo "Unsafe lock check returned $status, expected 4" >&2; exit 1; }
chmod 0600 "$root/State/instance.lock"
run
echo 'packaged_startup=passed'
