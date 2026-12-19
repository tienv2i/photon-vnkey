#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
# Keep both engines away from the desktop profile and session bus.
if [[ ${1:-} != private ]]; then
    exec dbus-run-session -- bash "$0" private
fi
sandbox=$(mktemp -d)
export HOME=$sandbox XDG_CONFIG_HOME=$sandbox/config XDG_DATA_HOME=$sandbox/data
export XDG_CACHE_HOME=$sandbox/cache XDG_RUNTIME_DIR=$sandbox XDG_STATE_HOME=$sandbox/state
unset DISPLAY WAYLAND_DISPLAY
staged_addon_dir=$(dirname "$(find "$PWD/build/stage" -name 'libphoton-vnkey.so' | head -n 1)")
sys_addon_dir=$(pkg-config --variable=addondir Fcitx5Core 2>/dev/null || true)
addon_dirs="$staged_addon_dir"
for d in "$sys_addon_dir" /usr/lib64/fcitx5 /usr/lib/fcitx5 /usr/lib/*-linux-gnu/fcitx5; do
    if [[ -n $d && -d $d && ":$addon_dirs:" != *":$d:"* ]]; then
        addon_dirs="$addon_dirs:$d"
    fi
done
export FCITX_ADDON_DIRS="$addon_dirs"
export XDG_DATA_DIRS="$PWD/build/stage/usr/share:/usr/share"
fcitx5 --disable all --enable keyboard,dbus,photon-vnkey >build/photon-smoke.log 2>&1 &
pid=$!
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    rm -rf -- "$sandbox"
}
trap cleanup EXIT
gdbus wait --session --timeout 10 org.fcitx.Fcitx5
test -r build/stage/usr/share/icons/hicolor/scalable/status/fcitx-photon-vnkey-gnome.svg
test -x build/stage/usr/bin/fcitx5-photon-vnkey-settings
python3 test/settings.py
