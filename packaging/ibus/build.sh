#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
build=${2:-"$root/build"}
build=$(realpath -m "$build")
out=${3:-"$build/packages"}
mkdir -p "$out"
out=$(realpath "$out")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cmake -S "$root" -B "$build" -DCMAKE_INSTALL_PREFIX=/usr -DPHOTON_FCITX5=OFF \
    -DPHOTON_IBUS=ON -DPHOTON_IBUS_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --parallel
ctest --test-dir "$build" --output-on-failure
DESTDIR="$work/stage" cmake --install "$build" --component ibus
cd "$work"
install -Dm644 "$root/LICENSE" "$root/NOTICE" "$root"/LICENSES/* -t stage/usr/share/doc/photon-vnkey-ibus/
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build/CMakeCache.txt")
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
case ${1:?expected arch, deb or rpm} in
    arch)
        cp "$root/packaging/ibus/PKGBUILD" .
        PHOTON_PACKAGE_VERSION="$version" PKGDEST="$out" makepkg --nodeps --force --noconfirm
        ;;
    deb)
        mkdir stage/DEBIAN
        arch=$(dpkg --print-architecture)
        cat >stage/DEBIAN/control <<CONTROL
Package: photon-vnkey-ibus
Version: $version
Architecture: $arch
Maintainer: Photon VNKey <tienv2i@users.noreply.github.com>
Depends: ibus (>= 1.5.26), libibus-1.0-5, libglib2.0-0, libstdc++6, python3, python3-gi, python3-dbus, gir1.2-gtk-4.0, gir1.2-adw-1
Description: Vietnamese Telex and VNI for IBus
CONTROL
        dpkg-deb --root-owner-group --build stage "$out/photon-vnkey-ibus_${version}_${arch}.deb"
        ;;
    rpm)
        rpmbuild --define "_topdir $work" --define "_sourcedir $work" --define "photon_version $version" \
            -bb "$root/packaging/ibus/photon-vnkey-ibus.spec"
        cp RPMS/*/*.rpm "$out/"
        ;;
    *) exit 2 ;;
esac
