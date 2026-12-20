#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
if [[ ${1:-} != --private ]]; then
    exec dbus-run-session -- bash "$0" --private "$@"
fi
shift
sandbox=$(mktemp -d)
export GIO_USE_VFS=local HOME=$sandbox XDG_CONFIG_HOME=$sandbox/config XDG_RUNTIME_DIR=$sandbox
export XDG_DATA_HOME=$sandbox/data XDG_CACHE_HOME=$sandbox/cache GSETTINGS_BACKEND=keyfile
export GSETTINGS_SCHEMA_DIR=$1 IBUS_COMPONENT_PATH=$sandbox/component
export IBUS_ADDRESS="unix:path=$sandbox/bus"
unset DISPLAY WAYLAND_DISPLAY
mkdir "$IBUS_COMPONENT_PATH"
sed "s|<exec>.*</exec>|<exec>$1/ibus-engine-photon-vnkey</exec>|" "$1/photon-vnkey.xml" >"$IBUS_COMPONENT_PATH/photon-vnkey.xml"
ibus-daemon --single --cache=none --emoji-extension=disable --address="$IBUS_ADDRESS" >"$sandbox/daemon.log" 2>&1 &
pid=$!
cleanup() {
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
    cat "$sandbox/daemon.log"
    rm -rf -- "$sandbox"
}
trap cleanup EXIT
for i in {1..100}; do
    [[ -S $sandbox/bus ]] && break
    sleep .05
done
"$1/check-ibus" "$2"
