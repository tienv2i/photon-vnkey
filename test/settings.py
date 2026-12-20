# SPDX-License-Identifier: GPL-3.0-or-later
import sys
import os
import subprocess
from pathlib import Path
if not os.environ["HOME"].startswith("/tmp/") or os.environ["HOME"] != os.environ.get("XDG_RUNTIME_DIR"):
    sys.exit("Use ./dev plugin to run this test in a temporary session.")
sys.path.insert(0, str(Path("settings-gui").resolve()))
from main import DEFAULTS, URI, controller, pack, rows

api = controller()
def read():
    return api.GetConfig(URI)[0]

def write(values):
    api.SetConfig(URI,pack(values))

assert read()["TypingMode"] == "0"
for mode in (1, 2, 3, 0):
    write({"TypingMode": mode})
    api.ReloadAddonConfig("photon-vnkey")
    assert read()["TypingMode"] == str(mode)
assert set(read()) == {*DEFAULTS, "Shortcuts", "Applications"}
shortcuts = {"0": {"Key": "ko", "Value": "không"}}
apps = {"0": {"Key": "editor", "Value": "Preedit"}}
write({**DEFAULTS, "VNI": True, "AutoRestore": False, "CommitOnReset": False, "VimMode": 2,
       "WordBreakKey": "Shift_R", "DeleteWordKey": "Alt+BackSpace", "RestoreKey": "",
       "ToggleMacroKey": "Control+Alt+m", "ToggleMethodKey": "Control+Alt+v",
       "Shortcuts": shortcuts, "Applications": apps})
api.ReloadAddonConfig("photon-vnkey")
result = read()
assert result["VNI"] == "True" and result["AutoRestore"] == "False" and result["CommitOnReset"] == "False"
assert result["VimMode"] == "2"
assert result["WordBreakKey"] == "Shift_R" and result["DeleteWordKey"] == "Alt+BackSpace"
assert result["RestoreKey"] == "" and result["ToggleMacroKey"] == "Control+Alt+m" and result["ToggleMethodKey"] == "Control+Alt+v"
assert rows(result["Shortcuts"]) == [("ko", "không")]
assert rows(result["Applications"]) == [("editor", "Preedit")]
if os.geteuid() != 0:
    subprocess.run(["./install.sh", "reset", "--backend", "fcitx5", "--yes"], check=True)
    result = read()
    assert all(result[k] == str(v) for k, v in DEFAULTS.items())
    assert not rows(result["Shortcuts"]) and not rows(result["Applications"])
write({**DEFAULTS, "Shortcuts": {}, "Applications": {}})
assert not rows(read()["Shortcuts"]) and not rows(read()["Applications"])
print("Settings round-trip passed")
