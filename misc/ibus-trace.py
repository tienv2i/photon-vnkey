#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Photon VNKey contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Capture and decode live IBus Engine D-Bus traffic for debugging Photon VNKey."""

import argparse
import datetime
import os
import re
import select
import signal
import subprocess
import sys
import time
from pathlib import Path

CAPS = [
    (1 << 0, "PREEDIT"),
    (1 << 1, "AUX"),
    (1 << 2, "LOOKUP"),
    (1 << 3, "FOCUS"),
    (1 << 4, "PROP"),
    (1 << 5, "SURROUNDING"),
    (1 << 6, "OSK"),
    (1 << 7, "SYNC"),
]

MODS = [
    (1 << 0, "Shift"),
    (1 << 2, "Ctrl"),
    (1 << 3, "Alt"),
    (1 << 26, "Super"),
    (1 << 30, "RELEASE"),
    (1 << 31, "FORWARD"),
]

SPECIAL_KEYS = {
    0xFF08: "BackSpace",
    0xFF09: "Tab",
    0xFF0D: "Return",
    0xFF1B: "Escape",
    0xFF51: "Left",
    0xFF52: "Up",
    0xFF53: "Right",
    0xFF54: "Down",
    0xFFFF: "Delete",
    0xFFE1: "Shift_L",
    0xFFE2: "Shift_R",
    0xFFE3: "Control_L",
    0xFFE4: "Control_R",
    0xFFE9: "Alt_L",
    0xFFEA: "Alt_R",
    0x0020: "space",
}

ENGINE_MEMBERS = {
    "ProcessKeyEvent",
    "SetCapabilities",
    "SetContentType",
    "SetSurroundingText",
    "FocusIn",
    "FocusOut",
    "Reset",
    "Enable",
    "Disable",
    "CommitText",
    "DeleteSurroundingText",
    "UpdatePreeditText",
    "UpdatePreeditTextWithMode",
    "ForwardKeyEvent",
    "RequireSurroundingText",
}

HEADER_RE = re.compile(
    r"^(method call|signal|method return)\s+time=([0-9.]+)\s+.*?"
    r"(?:interface=([^; ]+);\s+member=([^; \n]+)|reply_serial=(\d+))"
)


def key_name(keyval: int) -> str:
    if keyval in SPECIAL_KEYS:
        return SPECIAL_KEYS[keyval]
    if 32 < keyval < 127:
        return repr(chr(keyval))
    return f"0x{keyval:x}"


def decode_flags(val: int, table: list[tuple[int, str]]) -> str:
    names = [name for bit, name in table if val & bit]
    return "|".join(names) if names else "0"


def extract_ibus_text(lines: list[str]) -> str | None:
    # In dbus-monitor output for IBusText: first string is "IBusText", second string is actual text.
    strings = re.findall(r'string "(.*)"', "\n".join(lines))
    if len(strings) >= 2 and strings[0] == "IBusText":
        return strings[1].replace('\\"', '"').replace("\\\\", "\\")
    return None


def extract_numbers(lines: list[str]) -> list[int]:
    return [int(m) for m in re.findall(r"(?:uint32|int32)\s+(-?\d+)", "\n".join(lines))]


def extract_bools(lines: list[str]) -> list[bool]:
    return [m == "true" for m in re.findall(r"boolean\s+(true|false)", "\n".join(lines))]


def format_event(ts: float, t0: float, kind: str, member: str, body: list[str]) -> tuple[str | None, list[str]]:
    dt = ts - t0
    notes: list[str] = []
    nums = extract_numbers(body)
    text = extract_ibus_text(body)

    if member == "ProcessKeyEvent" and len(nums) >= 3:
        kv, kc, st = nums[0], nums[1], nums[2]
        is_rel = bool(st & (1 << 30))
        if is_rel and kv not in (0xFFE3, 0xFFE4, 0xFFE1, 0xFFE2):
            return None, notes
        phase = "REL  " if is_rel else "KEY  "
        mods = decode_flags(st & ~(1 << 30), MODS)
        return f"+{dt:7.3f}s  {phase} {key_name(kv):<10} code={kc:<3} mods={mods}", notes

    if member == "SetCapabilities" and nums:
        return f"+{dt:7.3f}s  CAPS  {decode_flags(nums[0], CAPS)} (0x{nums[0]:x})", notes

    if member == "SetContentType" and len(nums) >= 2:
        return f"+{dt:7.3f}s  TYPE  purpose={nums[0]} hints=0x{nums[1]:x}", notes

    if member == "SetSurroundingText":
        cursor = nums[-2] if len(nums) >= 2 else -1
        anchor = nums[-1] if len(nums) >= 2 else -1
        sel = " [SELECTION]" if cursor != anchor else ""
        if text is not None and any(ch in text for ch in ("\u200b", "\ufeff", "\u00a0")):
            notes.append("invisible-char-in-surrounding")
        if text == "":
            notes.append("empty-surrounding")
        return f"+{dt:7.3f}s  SURR  text={text!r} cursor={cursor} anchor={anchor}{sel}", notes

    if member == "CommitText":
        return f"+{dt:7.3f}s  --> COMMIT  {text!r}", notes

    if member == "DeleteSurroundingText" and len(nums) >= 2:
        return f"+{dt:7.3f}s  --> DELETE  offset={nums[0]} count={nums[1]}", notes

    if member in ("UpdatePreeditText", "UpdatePreeditTextWithMode"):
        bools = extract_bools(body)
        vis = bools[0] if bools else True
        if vis and text:
            notes.append("preedit-used")
        return f"+{dt:7.3f}s  --> PREEDIT {text!r} visible={vis}", notes

    if member == "ForwardKeyEvent" and len(nums) >= 3:
        kv, kc, st = nums[0], nums[1], nums[2]
        if st & (1 << 30):
            return None, notes
        return f"+{dt:7.3f}s  --> FORWARD {key_name(kv)} code={kc} state=0x{st:x}", notes

    if member in ("FocusIn", "FocusOut", "Reset", "Enable", "Disable"):
        return f"+{dt:7.3f}s  EVT   {member}", notes

    return None, notes


def main() -> int:
    parser = argparse.ArgumentParser(description="Trace live Photon VNKey IBus events.")
    parser.add_argument("-o", "--output", help="Log file path (default: /tmp/photon-ibus-trace-<timestamp>.log)")
    parser.add_argument("-d", "--duration", type=float, default=0, help="Auto-stop after N seconds (0 = Ctrl+C)")
    args = parser.parse_args()

    try:
        address = subprocess.check_output(["ibus", "address"], text=True).strip()
    except Exception as exc:
        print(f"Không lấy được ibus address: {exc}", file=sys.stderr)
        return 1

    stamp = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    out_path = Path(args.output) if args.output else Path(f"/tmp/photon-ibus-trace-{stamp}.log")

    engine_name = subprocess.run(["ibus", "engine"], capture_output=True, text=True).stdout.strip()
    gsettings = subprocess.run(
        ["gsettings", "list-recursively", "local.photon.VNKey.IBus"],
        capture_output=True,
        text=True,
    ).stdout.strip()

    header = [
        f"=== Photon VNKey IBus Trace ({stamp}) ===",
        f"IBUS_ADDRESS: {address}",
        f"ACTIVE_ENGINE: {engine_name}",
        "--- GSettings ---",
        gsettings,
        "--- Events (Ctrl+C to stop) ---",
    ]

    proc = subprocess.Popen(
        ["dbus-monitor", "--address", address],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        bufsize=1,
    )

    stop = False

    def handle_sig(_signum, _frame):
        nonlocal stop
        stop = True
        proc.terminate()

    signal.signal(signal.SIGINT, handle_sig)
    signal.signal(signal.SIGTERM, handle_sig)

    t0: float | None = None
    start_wall = time.monotonic()
    cur_header: tuple[str, float, str, str] | None = None
    cur_body: list[str] = []
    counts: dict[str, int] = {}
    anomalies: list[str] = []
    last_edit_ts = 0.0

    def emit(line: str, fh):
        print(line, flush=True)
        fh.write(line + "\n")
        fh.flush()

    def flush_block(fh):
        nonlocal t0, last_edit_ts
        if not cur_header:
            return
        kind, ts, iface, member = cur_header
        if iface != "org.freedesktop.IBus.Engine" or member not in ENGINE_MEMBERS:
            return
        if t0 is None:
            t0 = ts
        line, notes = format_event(ts, t0, kind, member, cur_body)
        counts[member] = counts.get(member, 0) + 1
        if member in ("CommitText", "DeleteSurroundingText", "ForwardKeyEvent"):
            last_edit_ts = ts
        if member in ("Reset", "FocusOut") and last_edit_ts and (ts - last_edit_ts) < 0.15:
            anomalies.append(f"+{ts - t0:.3f}s {member} trong vòng {(ts - last_edit_ts) * 1000:.0f}ms sau edit")
        for n in notes:
            anomalies.append(f"+{ts - t0:.3f}s {n}")
        if line:
            emit(line, fh)

    with out_path.open("w", encoding="utf-8") as fh:
        for h in header:
            emit(h, fh)

        assert proc.stdout is not None
        while not stop:
            if args.duration > 0 and (time.monotonic() - start_wall) >= args.duration:
                proc.terminate()
                break
            ready, _, _ = select.select([proc.stdout], [], [], 0.2)
            if not ready:
                continue
            raw = proc.stdout.readline()
            if not raw:
                break
            m = HEADER_RE.match(raw)
            if m:
                flush_block(fh)
                kind = m.group(1)
                ts = float(m.group(2))
                iface = m.group(3) or ""
                member = m.group(4) or ""
                cur_header = (kind, ts, iface, member)
                cur_body = []
            else:
                cur_body.append(raw.rstrip("\n"))

        flush_block(fh)
        emit("\n--- Summary ---", fh)
        emit(f"Counts: {counts}", fh)
        if anomalies:
            emit("Anomalies detected:", fh)
            for a in anomalies[:30]:
                emit(f"  - {a}", fh)
        emit(f"Saved to: {out_path}", fh)

    try:
        proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        proc.kill()
    return 0


if __name__ == "__main__":
    sys.exit(main())
