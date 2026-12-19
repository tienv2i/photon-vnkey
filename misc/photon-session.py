#!/usr/bin/python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Link a local development build and manage the current Fcitx5 session."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

import dbus

SERVICE = "org.fcitx.Fcitx5"
IM = "photon-vnkey"
ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
STAGE = BUILD / "stage/usr"
DATA = Path(os.getenv("XDG_DATA_HOME", Path.home() / ".local/share"))
LIBRARY = BUILD / "src/libphoton-vnkey.so"
MODULE = Path.home() / ".local/lib/fcitx5/libphoton-vnkey.so"
ADDON = DATA / "fcitx5/addon/photon-vnkey.conf"
MANIFEST = DATA / "photon-vnkey-dev/links.json"


def points_to(path, target):
    return path.is_symlink() and path.readlink() == target


def link_plan():
    conf = BUILD / "photon-dev.conf"
    template = (BUILD / "src/photon-vnkey-addon.conf").read_text()
    conf.write_text(template.replace("Library=libphoton-vnkey", f"Library={MODULE.with_suffix('')}"))
    links = {MODULE: LIBRARY, ADDON: conf}
    for line in (BUILD / "install_manifest.txt").read_text().splitlines():
        rel = Path(line).relative_to("/usr")
        if rel.parts[0] == "bin":
            dest = Path.home() / ".local" / rel
        elif rel.parts[:2] in (("share", "icons"), ("share", "applications"), ("share", "fcitx5")):
            dest = DATA / rel.relative_to("share")
            if dest == ADDON:
                continue
        else:
            continue
        links[dest] = STAGE / rel
    return links


def update_links(remove=False):
    old = {}
    if MANIFEST.exists():
        old = {Path(k): Path(v) for k, v in json.loads(MANIFEST.read_text()).items()}
    links = {} if remove else link_plan()
    for dest, src in links.items():
        if not src.is_file():
            sys.exit(f"Missing build output: {src}")
        if os.path.lexists(dest) and not points_to(dest, src):
            sys.exit(f"Refusing to overwrite {dest}")
    for dest, src in old.items():
        if dest not in links and src.is_relative_to(BUILD) and points_to(dest, src):
            dest.unlink()
    if remove:
        MANIFEST.unlink(missing_ok=True)
        return
    MANIFEST.parent.mkdir(parents=True, exist_ok=True)
    MANIFEST.write_text(json.dumps({str(k): str(v) for k, v in links.items()}, indent=2))
    for dest, src in links.items():
        if not points_to(dest, src):
            dest.parent.mkdir(exist_ok=True, parents=True)
            dest.symlink_to(src)


def controller(bus):
    return dbus.Interface(bus.get_object(SERVICE, "/controller"), "org.fcitx.Fcitx.Controller1")


def restart(bus, current):
    owner = bus.get_name_owner(SERVICE)
    current.Restart()
    for _ in range(100):
        time.sleep(0.1)
        try:
            if bus.get_name_owner(SERVICE) != owner:
                new = controller(bus)
                new.CurrentInputMethodGroup()
                return new
        except dbus.DBusException:
            pass
    sys.exit("Fcitx5 did not restart in time. Check fcitx5-remote -n.")


def membership(current, group, enable):
    layout, items = current.InputMethodGroupInfo(group)
    names = [str(item[0]) for item in items]
    if (IM in names) == enable:
        return
    if enable:
        items.append((IM, ""))
    else:
        items[:] = [item for item in items if item[0] != IM]
        if not items:
            items.append(("keyboard-us", ""))
    current.SetInputMethodGroupInfo(group, layout, items)
    if list(current.InputMethodGroupInfo(group)[1]) != list(items):
        sys.exit("Fcitx5 did not retain the requested input method list.")


def verify(bus, current):
    config, _ = current.GetConfig("fcitx://config/addon/" + IM)
    if "VNI" not in config or "VietnameseOn" in config:
        sys.exit("Unexpected settings. Run ./dev reload.")
    daemon = dbus.Interface(bus.get_object("org.freedesktop.DBus", "/org/freedesktop/DBus"),
                            "org.freedesktop.DBus")
    pid = daemon.GetConnectionUnixProcessID(SERVICE)
    with open(f"/proc/{pid}/maps") as maps:
        if not any(line.rstrip().endswith(str(LIBRARY)) for line in maps):
            sys.exit("Fcitx5 has not loaded this build. Run ./dev reload.")
    print(f"Loaded: {LIBRARY} (PID {pid})")


def main(action):
    linked = points_to(ADDON, BUILD / "photon-dev.conf") and points_to(MODULE, LIBRARY)
    if action != "install" and not linked:
        sys.exit("Photon VNKey dev is not linked.")
    if action == "linked":
        return
    bus = dbus.SessionBus()
    current = controller(bus)
    group = current.CurrentInputMethodGroup()
    previous = current.CurrentInputMethod()
    if action == "status":
        verify(bus, current)
    else:
        if not current.CanRestart():
            sys.exit("This Fcitx5 session does not support Restart.")
        if action == "uninstall":
            membership(current, group, False)
            update_links(remove=True)
        elif action in ("install", "reload"):
            update_links()
        if action != "restart" and shutil.which("gtk-update-icon-cache"):
            subprocess.run(["gtk-update-icon-cache", "-q", "-f", "-t", DATA / "icons/hicolor"], check=False)
        current.Save()
        current = restart(bus, current)
        if action != "uninstall":
            verify(bus, current)
            membership(current, group, True)
        if previous and (previous != IM or action != "uninstall"):
            # GNOME clients reconnect asynchronously after the bus name changes.
            for _ in range(12):
                current.SetCurrentIM(previous)
                time.sleep(0.1)
                if current.CurrentInputMethod() == previous:
                    break
            else:
                sys.exit(f"Could not restore {previous}. Check fcitx5-remote -n.")
        current.Save()
    print("Group:", group, " | Active:", current.CurrentInputMethod())
    print("Methods:", ", ".join(str(i[0]) for i in current.InputMethodGroupInfo(group)[1]))


if __name__ == "__main__":
    main(sys.argv[1])
