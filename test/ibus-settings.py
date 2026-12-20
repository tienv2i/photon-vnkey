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
from main import Adw, HOTKEYS, Window, ibus_config, save_ibus

initial = ibus_config()
before = subprocess.check_output(["gsettings", "list-recursively", "local.photon.VNKey.IBus"])
updated = {
    **initial,
    "VNI": True,
    "TypingMode": 2,
    "WMode": 2,
    "MacrosEnabled": True,
    "ToggleMethodKey": "Control+Shift+V",
    "Shortcuts": {"0": {"Key": "ko", "Value": "không"}},
}
assert save_ibus(updated)
saved = ibus_config()
assert saved["VNI"] and saved["TypingMode"] == 2 and saved["WMode"] == 2
assert saved["MacrosEnabled"] and saved["ToggleMethodKey"] == "Control+Shift+V"
assert saved["Shortcuts"] == {"0": {"Key": "ko", "Value": "không"}}

app = Adw.Application(application_id="local.photon.VNKey.IBus.Test")
app.register(None)
window = Window(app, saved)
assert set(window.hotkeys.keys()) == {k for k, _, _ in HOTKEYS}
assert not window.controls["WMode"].get_visible()
window.controls["VNI"].set_selected(0)
assert window.controls["WMode"].get_visible()
window.controls["TypingMode"].set_selected(0)
window.save()
after = ibus_config()
assert after["TypingMode"] == 0 and not after["VNI"]
assert after["Shortcuts"] == {"0": {"Key": "ko", "Value": "không"}}

subprocess.run([root / "install.sh", "reset", "--backend", "ibus", "--yes"], check=True)
assert subprocess.check_output(["gsettings", "list-recursively", "local.photon.VNKey.IBus"]) == before
print("IBus settings round-trip passed")
