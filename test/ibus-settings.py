# SPDX-License-Identifier: GPL-3.0-or-later
import os
import subprocess
import sys
from pathlib import Path

if os.getenv("GSETTINGS_BACKEND") != "keyfile" or not os.environ["HOME"].startswith("/tmp/"):
    sys.exit("Run in a private test session")

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "settings-gui"))
sys.argv[0] = "ibus-photon-vnkey-settings"
from main import Adw, IBUS_KEYS, Window, ibus_config, save_ibus

initial = ibus_config()
before = subprocess.check_output(["gsettings", "list-recursively", "local.photon.VNKey.IBus"])
assert save_ibus({**initial, "VNI": True, "WMode": 2, "Direct": True})
assert ibus_config() == {**initial, "VNI": True, "WMode": 2, "Direct": True}
app = Adw.Application(application_id="local.photon.VNKey.IBus.Test")
app.register(None)
window = Window(app, ibus_config())
assert window.controls.keys() == IBUS_KEYS.keys()
assert not window.controls["WMode"].get_visible()
window.controls["VNI"].set_selected(0)
assert window.controls["WMode"].get_visible()
window.save()
assert ibus_config()["Direct"] and not ibus_config()["VNI"]
subprocess.run([root / "install.sh", "reset", "--backend", "ibus", "--yes"], check=True)
assert subprocess.check_output(["gsettings", "list-recursively", "local.photon.VNKey.IBus"]) == before
print("IBus settings round-trip passed")
