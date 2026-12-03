#!/usr/bin/env bash
# Development-only test. No compositor/trace tooling is shipped in AppImage.
set -euo pipefail
umask 077
[[ $# == 1 ]] || { echo 'Usage: check-wayland-ui.sh /path/to/trusted.AppImage' >&2; exit 2; }
app=$(realpath -- "$1")
tmp=$(mktemp -d)
pid=
cleanup(){
    if [[ -n "$pid" ]]; then kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; fi
    rm -rf -- "$tmp"
}
trap cleanup EXIT
mkdir -m700 "$tmp/home" "$tmp/runtime"
(cd "$tmp" && timeout 90 "$app" --appimage-extract >/dev/null)
export HOME="$tmp/home" XDG_RUNTIME_DIR="$tmp/runtime" WAYLAND_DISPLAY=uft-test
unset DISPLAY WAYLAND_SOCKET XDG_CACHE_HOME XDG_CONFIG_HOME XDG_DATA_HOME XDG_STATE_HOME
export GDK_BACKEND=wayland GSK_RENDERER=cairo GTK_A11Y=none
weston --backend=headless --renderer=pixman --shell=kiosk-shell.so --socket="$WAYLAND_DISPLAY" \
    --width=1920 --height=1080 --idle-time=0 --no-config --log="$tmp/weston.log" &
pid=$!
# Readiness polling is only in this bounded development test, never the app.
for i in $(seq 1 100); do
    [[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] && break
    kill -0 "$pid" 2>/dev/null || { cat "$tmp/weston.log"; exit 1; }
    sleep 0.1
done
[[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ]] || { cat "$tmp/weston.log"; exit 1; }
# AF_UNIX compositor/session traffic is expected. This checks only
# attempted IPv4/IPv6 connect/sendto/sendmsg syscalls in the traced app.
timeout 40 dbus-run-session -- strace -f -qq -e trace=connect,sendto,sendmsg \
    -o "$tmp/network.trace" "$tmp/squashfs-root/AppRun" --check-wayland
if grep -E 'sa_family=AF_INET6?[,}]' "$tmp/network.trace" >/dev/null; then
    echo 'Unexpected IPv4/IPv6 socket destination in model-free GUI diagnostic.' >&2
    exit 1
fi
echo 'wayland_model_free_inet_destination_check=passed'

# Final-state check of a fresh disposable HOME, not a trace of transient
# writes or paths outside HOME. No user preferences are present.
root="$HOME/.UndefinedFantasticTranslation"
[[ -d "$root" && ! -L "$root" ]] || { echo 'Private application root missing or unsafe.' >&2; exit 1; }
outside=$(find "$HOME" -mindepth 1 -maxdepth 1 ! -name .UndefinedFantasticTranslation -print -quit)
if [[ -n "$outside" ]]; then
    echo 'Unexpected persistent entry outside application root in disposable HOME.' >&2
    exit 1
fi
dictionary=$(find "$root/Dictionaries" -mindepth 1 -print -quit)
if [[ -e "$root/Config/preferences-v1" || -L "$root/Config/preferences-v1" || -n "$dictionary" ]]; then
    echo 'Model-free GUI unexpectedly persisted settings or dictionary data.' >&2
    exit 1
fi
echo 'wayland_model_free_home_final_state_check=passed'
