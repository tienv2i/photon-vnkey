#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

repo=tienv2i/photon-vnkey
version=${PHOTON_VERSION:-latest}
action=
backend=
source_build=false
yes=false
root=
if [[ -f ${BASH_SOURCE[0]:-} ]]; then
    root=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
fi

fail() { echo "$*" >&2; exit 1; }
usage() {
    cat <<'HELP'
Usage: ./install.sh [install|update|uninstall|reset|status] [--backend fcitx5|ibus]
                    [--source | --version vX.Y.Z] [--yes]

No arguments opens the interactive menu on a terminal.
--source uses the local checkout. Fcitx5 uses ./dev, IBus builds a system package.
--yes skips the confirmation for reset or uninstall.
Reset backs up only the selected backend. Uninstall keeps preferences.
HELP
}

menu() {
    echo '1. Fcitx5   2. IBus   0. Thoát'
    read -r -p 'Chọn bộ gõ [1/2] ' selection </dev/tty
    case $selection in
        1) backend=fcitx5 ;;
        2) backend=ibus ;;
        0) exit 0 ;;
        *) fail 'Invalid backend' ;;
    esac
    echo '1. Cài đặt   2. Cập nhật   3. Gỡ cài đặt   4. Đặt lại mặc định   5. Trạng thái   0. Thoát'
    read -r -p 'Chọn thao tác ' selection </dev/tty
    case $selection in
        1) action=install ;;
        2) action=update ;;
        3) action=uninstall ;;
        4) action=reset ;;
        5) action=status ;;
        0) exit 0 ;;
        *) fail 'Invalid action' ;;
    esac
    if [[ -x $root/dev && -n $root && $action != reset && $action != status ]]; then
        read -r -p 'Dùng mã nguồn trong thư mục này? [y/N] ' selection </dev/tty
        if [[ $selection = [yY] ]]; then source_build=true; fi
    fi
}

if [[ $# == 0 ]] && ( : </dev/tty ) 2>/dev/null; then menu; fi
while (($#)); do
    case $1 in
        install|update|uninstall|reset|status)
            [[ -z $action ]] || fail 'Choose one action'
            action=$1 ;;
        --backend) backend=${2:?Missing backend}; shift ;;
        --version) version=${2:?Missing version}; shift ;;
        --source) source_build=true ;;
        --yes|-y) yes=true ;;
        --help|-h) usage; exit 0 ;;
        *) fail "Unknown option: $1" ;;
    esac
    shift
done
action=${action:-install}
backend=${backend:-fcitx5}
case $backend in
    fcitx5) package=photon-vnkey ;;
    ibus) package=photon-vnkey-ibus ;;
    *) fail 'Expected fcitx5 or ibus' ;;
esac
((EUID != 0)) || fail 'Run as your desktop user. The package manager will request sudo.'
if $source_build; then
    [[ -n $root && -x $root/dev ]] || fail 'Run --source from the Photon VNKey checkout.'
    [[ $version == latest ]] || fail 'Choose --source or --version.'
fi
if [[ $action == reset || $action == uninstall ]] && ! $yes; then
    ( : </dev/tty ) 2>/dev/null || fail 'Use --yes to confirm this action.'
    read -r -p "$action Photon VNKey ($backend)? [y/N] " reply </dev/tty
    [[ $reply == [yY] ]] || exit 0
fi

config=${XDG_CONFIG_HOME:-$HOME/.config}/fcitx5/conf/photon-vnkey.conf
schema=local.photon.VNKey.IBus
reset_settings() {
    local backup
    umask 077
    local dir=${XDG_STATE_HOME:-$HOME/.local/state}/photon-vnkey/backups
    mkdir -p "$dir"
    backup=$(mktemp -d "$dir/$backend.XXXXXXXX")
    if [[ $backend == ibus ]]; then
        gsettings list-recursively "$schema" >"$backup/settings.txt"
        gsettings reset-recursively "$schema"
    else
        [[ -f $config && ! -L $config ]] || fail "No regular settings file at $config"
        cp -- "$config" "$backup/"
        python3 - "$config" "$backup" <<'PY'
import os
import shutil
import sys
from pathlib import Path
import dbus

path = Path(sys.argv[1])
service = "org.fcitx.Fcitx5"
controller = None
if "DBUS_SESSION_BUS_ADDRESS" in os.environ:
    bus = dbus.SessionBus()
    if bus.name_has_owner(service):
        controller = dbus.Interface(bus.get_object(service, "/controller"), "org.fcitx.Fcitx.Controller1")
path.unlink()
if controller is not None:
    try:
        controller.ReloadAddonConfig("photon-vnkey")
    except dbus.DBusException:
        shutil.copy2(Path(sys.argv[2]) / path.name, path)
        raise
PY
    fi
    echo "Backup: $backup"
}

if [[ $action == reset ]]; then reset_settings; exit 0; fi
if [[ $action == status ]]; then
    if [[ $backend == ibus ]]; then
        [[ -r /usr/share/ibus/component/photon-vnkey.xml ]] || fail 'IBus component not installed'
        sed -n 's/.*<version>\(.*\)<\/version>.*/Photon VNKey (IBus) \1/p' /usr/share/ibus/component/photon-vnkey.xml
        gsettings list-recursively "$schema"
    elif $source_build; then
        exec "$root/dev" status
    else
        command -v fcitx5-photon-vnkey-settings || fail 'Fcitx5 addon not installed'
        fcitx5-remote -n || echo 'Fcitx5 is not running'
    fi
    exit 0
fi
if $source_build && [[ $backend == fcitx5 ]]; then
    case $action in
        uninstall) exec "$root/dev" uninstall ;;
        *) exec "$root/dev" install ;;
    esac
fi

source /etc/os-release
case " $ID ${ID_LIKE:-} " in
    *" arch "*|*" cachyos "*|*" endeavouros "*|*" manjaro "*|*" garuda "*|*" artix "*) kind=arch ;;
    *" fedora "*|*" rhel "*|*" centos "*|*" rocky "*|*" almalinux "*|*" nobara "*|*" suse "*|*" opensuse "*) kind=rpm ;;
    *" debian "*|*" ubuntu "*|*" linuxmint "*|*" pop "*|*" zorin "*|*" elementary "*|*" neon "*) kind=deb ;;
    *) fail "Unsupported distribution: $ID" ;;
esac
if [[ $action == uninstall ]]; then
    case $kind in
        arch) sudo pacman -R --noconfirm "$package" ;;
        deb) sudo apt-get remove -y --no-auto-remove "$package" ;;
        rpm) sudo rpm -e "$package" ;;
    esac
    echo "Removed $package. User preferences kept. Sign out and back in to refresh input sources."
    exit 0
fi

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
download() {
    local api="https://api.github.com/repos/$repo/releases" url sums file hash
    if [[ $version != latest ]]; then api="$api/tags/$version"; fi
    curl -fsSL "$api" -o "$work/release.json"
    read -r url sums < <(python3 - "$work/release.json" "$package" "$kind" "$(uname -m)" <<'PY'
import json
import re
import sys

path, package, kind, arch = sys.argv[1:]
with open(path) as stream:
    data = json.load(stream)
release = data[0] if isinstance(data, list) and data else data
if not release:
    sys.exit("No release available")
suffix = {"arch": ".pkg.tar.zst", "rpm": ".rpm", "deb": ".deb"}[kind]
if kind == "deb":
    arch = {"x86_64": "amd64", "aarch64": "arm64"}.get(arch, arch)
assets = {a["name"]: a["browser_download_url"] for a in release.get("assets", [])}
matches = [url for name, url in assets.items()
           if re.match(re.escape(package) + r"[-_]\d", name) and name.endswith(arch + suffix)]
if len(matches) != 1 or "SHA256SUMS" not in assets:
    sys.exit(f"No unique verified {package} package for {kind}/{arch}. Try --source from the checkout.")
print(matches[0], assets["SHA256SUMS"])
PY
    ) || fail "Cannot select release package."
    file=${url##*/}
    [[ $file == "$package"[-_]* && $file != */* ]] || fail 'Invalid release filename'
    curl -fsSL "$sums" -o "$work/SHA256SUMS"
    hash=$(awk -v f="$file" '{n=$2; gsub(/~/, ".", n); if (n == f || $2 == f) {print $1; exit}}' "$work/SHA256SUMS")
    [[ $hash =~ ^[0-9a-f]{64}$ ]] || fail "Missing checksum for $file"
    artifact=$work/$file
    curl -fsSL "$url" -o "$artifact"
    echo "$hash  $artifact" | sha256sum -c -
}

if $source_build; then
    bash "$root/packaging/ibus/build.sh" "$kind" "$root/build" "$work"
    artifacts=("$work"/photon-vnkey-ibus[-_]*)
    [[ ${#artifacts[@]} == 1 && -f ${artifacts[0]} ]] || fail 'Expected one IBus package'
    artifact=${artifacts[0]}
else
    download
fi
case $kind in
    arch) sudo pacman -U --noconfirm "$artifact" ;;
    deb) sudo apt-get install -y "$artifact" ;;
    rpm)
        if command -v dnf >/dev/null; then sudo dnf install -y "$artifact"
        elif command -v zypper >/dev/null; then sudo zypper --non-interactive install --allow-unsigned-rpm "$artifact"
        else sudo rpm -Uvh "$artifact"
        fi ;;
esac
if [[ $backend == ibus ]]; then
    echo 'Add Vietnamese → Photon VNKey in your input sources. Sign out and back in if it is missing.'
    exit 0
fi
if command -v python3 >/dev/null 2>&1; then
    python3 - <<'PY' || true
import time
try:
    import dbus
    bus = dbus.SessionBus()
    if not bus.name_has_owner("org.fcitx.Fcitx5"):
        raise SystemExit(0)
    ctrl = lambda: dbus.Interface(
        bus.get_object("org.fcitx.Fcitx5", "/controller"),
        "org.fcitx.Fcitx.Controller1",
    )
    c = ctrl()
    group = c.CurrentInputMethodGroup()
    previous = c.CurrentInputMethod()
    if c.CanRestart():
        c.Save()
        owner = bus.get_name_owner("org.fcitx.Fcitx5")
        c.Restart()
        for _ in range(80):
            time.sleep(0.1)
            try:
                if bus.get_name_owner("org.fcitx.Fcitx5") != owner:
                    c = ctrl()
                    c.CurrentInputMethodGroup()
                    break
            except dbus.DBusException:
                pass
        else:
            raise RuntimeError("Fcitx5 restart timed out")
    layout, items = c.InputMethodGroupInfo(group)
    if not any(str(i[0]) == "photon-vnkey" for i in items):
        items.append(("photon-vnkey", ""))
        c.SetInputMethodGroupInfo(group, layout, items)
        c.Save()
        print("Added Photon VNKey to active Fcitx5 group:", group)
    else:
        print("Photon VNKey is in the active Fcitx5 group.")
    if previous and c.CurrentInputMethod() != previous:
        c.SetCurrentIM(previous)
        c.Save()
except Exception as exc:
    print(f"Note: restart Fcitx5 manually to load Photon VNKey ({exc}).")
PY
fi

echo "Photon VNKey installed successfully."
