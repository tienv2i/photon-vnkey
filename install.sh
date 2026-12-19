#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Multi-distro installer for Photon VNKey:
#   curl -fsSL https://raw.githubusercontent.com/tienv2i/photon-vnkey/main/install.sh | bash
set -euo pipefail

REPO="tienv2i/photon-vnkey"
TARGET_VERSION="${PHOTON_VERSION:-latest}"
FROM_SOURCE=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --source) FROM_SOURCE=1; shift ;;
        --version) TARGET_VERSION="${2:?Missing version}"; shift 2 ;;
        -h|--help)
            cat <<'EOF'
Usage: install.sh [--source] [--version <tag>]

  --source          Build and link from the local checkout via ./dev install
  --version <tag>   Install a specific GitHub release tag (default: latest)
EOF
            exit 0 ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1 ;;
    esac
done

SCRIPT_DIR=""
if [[ -n ${BASH_SOURCE[0]:-} && -f ${BASH_SOURCE[0]} ]]; then
    SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
fi

if [[ $FROM_SOURCE -eq 1 ]]; then
    if [[ -n $SCRIPT_DIR && -x "$SCRIPT_DIR/dev" ]]; then
        exec "$SCRIPT_DIR/dev" install
    fi
    echo "Error: --source must be run from a Photon VNKey source checkout." >&2
    exit 1
fi

if [[ $EUID -eq 0 ]]; then
    echo "Please run this script as your normal desktop user (not root); sudo will be used only for package installation." >&2
    exit 1
fi

if [[ ! -r /etc/os-release ]]; then
    echo "Cannot detect Linux distribution (/etc/os-release missing)." >&2
    exit 1
fi
# shellcheck source=/dev/null
source /etc/os-release
OS_ID="${ID:-unknown}"
OS_LIKE="${ID_LIKE:-}"
ARCH=$(uname -m)

PKG_KIND=""
case " $OS_ID $OS_LIKE " in
    *" arch "*|*" cachyos "*|*" endeavouros "*|*" manjaro "*|*" garuda "*|*" artix "*)
        PKG_KIND="arch" ;;
    *" fedora "*|*" rhel "*|*" centos "*|*" rocky "*|*" almalinux "*|*" nobara "*|*" suse "*|*" opensuse "*)
        PKG_KIND="rpm" ;;
    *" debian "*|*" ubuntu "*|*" linuxmint "*|*" pop "*|*" zorin "*|*" elementary "*|*" neon "*)
        PKG_KIND="deb" ;;
esac

if [[ -z $PKG_KIND ]]; then
    if [[ -n $SCRIPT_DIR && -x "$SCRIPT_DIR/dev" ]]; then
        echo "No prebuilt package mapping for $OS_ID; building from local source..."
        exec "$SCRIPT_DIR/dev" install
    fi
    echo "Unsupported distribution: $OS_ID (ID_LIKE=$OS_LIKE). Clone the repo and run ./install.sh --source." >&2
    exit 1
fi

if ! command -v curl >/dev/null 2>&1; then
    echo "Error: curl is required." >&2
    exit 1
fi

if [[ $TARGET_VERSION == "latest" ]]; then
    API_URL="https://api.github.com/repos/${REPO}/releases"
else
    API_URL="https://api.github.com/repos/${REPO}/releases/tags/${TARGET_VERSION}"
fi

echo "Checking Photon VNKey release (${TARGET_VERSION}) for ${OS_ID} (${ARCH}, ${PKG_KIND})..."
RELEASE_JSON=$(curl -fsSL -H "Accept: application/vnd.github+json" "$API_URL")

read -r TAG PKG_URL SUMS_URL < <(python3 - "$PKG_KIND" "$ARCH" <<'PY' <<<"$RELEASE_JSON"
import json, sys

kind, arch = sys.argv[1], sys.argv[2]
data = json.load(sys.stdin)
release = data[0] if isinstance(data, list) else data
tag = release.get("tag_name", "")
assets = release.get("assets", [])

ext_map = {
    "rpm": ".rpm",
    "arch": ".pkg.tar.zst",
    "deb": ".deb",
}
arch_map = {
    "deb": {"x86_64": "amd64", "aarch64": "arm64"}.get(arch, arch),
    "rpm": arch,
    "arch": arch,
}
ext = ext_map[kind]
want_arch = arch_map[kind]

pkg_url = ""
sums_url = ""
for a in assets:
    name = a.get("name", "")
    url = a.get("browser_download_url", "")
    if name == "SHA256SUMS":
        sums_url = url
    elif "-debug-" in name or "-dbgsym" in name:
        continue
    elif name.endswith(ext) and want_arch in name:
        pkg_url = url

print(tag, pkg_url or "NONE", sums_url or "NONE")
PY
)

if [[ -z $TAG || $PKG_URL == "NONE" ]]; then
    echo "No matching ${PKG_KIND} package for ${ARCH} found in release ${TAG:-$TARGET_VERSION}." >&2
    if [[ -n $SCRIPT_DIR && -x "$SCRIPT_DIR/dev" ]]; then
        echo "Falling back to building from local source..."
        exec "$SCRIPT_DIR/dev" install
    fi
    exit 1
fi

TMPDIR=$(mktemp -d)
trap 'rm -rf -- "$TMPDIR"' EXIT

PKG_FILE="$TMPDIR/$(basename "$PKG_URL")"
echo "Downloading $(basename "$PKG_URL") (${TAG})..."
curl -fsSL -o "$PKG_FILE" "$PKG_URL"

if [[ $SUMS_URL != "NONE" ]] && command -v sha256sum >/dev/null 2>&1; then
    curl -fsSL -o "$TMPDIR/SHA256SUMS" "$SUMS_URL"
    echo "Verifying SHA-256 checksum..."
    pkg_base=$(basename "$PKG_FILE")
    expected_hash=$(awk -v f="$pkg_base" '{n=$2; gsub(/~/, ".", n); if (n == f || $2 == f) {print $1; exit}}' "$TMPDIR/SHA256SUMS")
    if [[ -z $expected_hash ]]; then
        echo "Warning: checksum entry for $pkg_base not found in SHA256SUMS." >&2
        exit 1
    fi
    echo "$expected_hash  $PKG_FILE" | sha256sum -c -
fi

echo "Installing $(basename "$PKG_FILE")..."
case "$PKG_KIND" in
    rpm)
        if command -v dnf >/dev/null 2>&1; then
            sudo dnf install -y "$PKG_FILE"
        elif command -v zypper >/dev/null 2>&1; then
            sudo zypper --non-interactive install --allow-unsigned-rpm "$PKG_FILE"
        else
            sudo rpm -Uvh "$PKG_FILE"
        fi
        ;;
    arch)
        sudo pacman -U --needed --noconfirm "$PKG_FILE"
        ;;
    deb)
        sudo apt-get update
        sudo apt-get install -y "$PKG_FILE"
        ;;
esac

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
    if c.CanRestart():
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
    layout, items = c.InputMethodGroupInfo(group)
    if not any(str(i[0]) == "photon-vnkey" for i in items):
        items.append(("photon-vnkey", ""))
        c.SetInputMethodGroupInfo(group, layout, items)
        c.Save()
        print("Added Photon VNKey to active Fcitx5 group:", group)
    else:
        print("Fcitx5 reloaded with Photon VNKey.")
except Exception as exc:
    print(f"Note: restart Fcitx5 manually to load Photon VNKey ({exc}).")
PY
fi

echo "Photon VNKey ${TAG} installed successfully."
