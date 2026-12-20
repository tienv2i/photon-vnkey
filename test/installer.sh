#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
sandbox=$(mktemp -d)
trap 'rm -rf -- "$sandbox"' EXIT
export HOME=$sandbox XDG_STATE_HOME=$sandbox/state XDG_CONFIG_HOME=$sandbox/config
export PATH=$sandbox:$PATH
export DBUS_SESSION_BUS_ADDRESS="unix:path=$sandbox/offline"
cat >"$sandbox/sudo" <<'SH'
#!/bin/bash
echo "$*" >>"$HOME/actions"
SH
cat >"$sandbox/curl" <<'SH'
#!/bin/bash
set -eu
url=$2
case $url in
    */releases) cp "$HOME/release.json" "$4" ;;
    *) cp "$HOME/${url##*/}" "$4" ;;
esac
SH
chmod +x "$sandbox/sudo" "$sandbox/curl"
# Simulate a session that resets to US when Fcitx5 restarts.
export PYTHONPATH=$sandbox
cat >"$sandbox/dbus.py" <<'PYTHON'
from pathlib import Path

class SessionBus:
    owner = "old"
    def name_has_owner(self, name): return True
    def get_name_owner(self, name): return self.owner
    def get_object(self, name, path): return self
    def CurrentInputMethodGroup(self): return "Default"
    def CurrentInputMethod(self): return "photon-vnkey" if self.owner == "old" else "keyboard-us"
    def CanRestart(self): return True
    def Restart(self): self.owner = "new"
    def InputMethodGroupInfo(self, group): return "us", [("photon-vnkey", "")]
    def Save(self): pass
    def SetCurrentIM(self, name): (Path.home() / "selected").write_text(name)

def Interface(bus, interface): return bus
PYTHON
source /etc/os-release
case " $ID ${ID_LIKE:-} " in
    *" arch "*) suffix="-1-$(uname -m).pkg.tar.zst" ;;
    *" debian "*|*" ubuntu "*) suffix="_$(dpkg --print-architecture).deb" ;;
    *" fedora "*|*" rhel "*) suffix="-1.$(uname -m).rpm" ;;
    *) exit 77 ;;
esac
(
    cd "$sandbox"
    echo fcitx >"photon-vnkey-1.6.0$suffix"
    echo ibus >"photon-vnkey-ibus-1.6.0$suffix"
    sha256sum photon-* >SHA256SUMS
    python3 - <<'PY'
import json
from pathlib import Path
assets = [{"name": p.name, "browser_download_url": "https://example.invalid/" + p.name}
          for p in [*Path(".").glob("photon-*"), Path("SHA256SUMS")]]
Path("release.json").write_text(json.dumps([{"assets": assets}]))
PY
)
./install.sh install --backend fcitx5
grep -qx photon-vnkey "$sandbox/selected"
grep -F "photon-vnkey-1.6.0$suffix" "$sandbox/actions"
./install.sh update --backend ibus
grep -F "photon-vnkey-ibus-1.6.0$suffix" "$sandbox/actions"
echo changed >>"$sandbox/photon-vnkey-ibus-1.6.0$suffix"
if ./install.sh install --backend ibus; then exit 1; fi
if ./install.sh install --backend invalid; then exit 1; fi
[[ $(wc -l <"$sandbox/actions") == 2 ]]
./install.sh uninstall --backend ibus --yes
tail -1 "$sandbox/actions" | grep -E ' photon-vnkey-ibus$'
