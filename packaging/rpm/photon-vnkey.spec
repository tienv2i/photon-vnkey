%global pkgver 1.7.0
%global debug_package %{nil}

Name:           photon-vnkey
Version:        1.7.0
Release:        1%{?dist}
Summary:        Minimal Vietnamese Unicode input method for Fcitx5
License:        GPL-3.0-or-later AND LGPL-2.1-or-later
URL:            https://github.com/tienv2i/photon-vnkey
Source0:        %{name}-%{pkgver}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  ninja-build
BuildRequires:  gcc-c++
BuildRequires:  pkgconfig(Fcitx5Core) >= 5.1
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(xcb-xtest)
BuildRequires:  pkgconfig(xcb-keysyms)
BuildRequires:  cargo
BuildRequires:  rust >= 1.88

Requires:       fcitx5 >= 5.1
Requires:       python3
Requires:       python3-dbus
Requires:       python3-gobject
Requires:       gtk4
Requires:       libadwaita

%description
Photon VNKey is a minimal, deterministic Vietnamese Unicode input method for
Fcitx5 on Linux supporting Telex and VNI with per-application typing modes
and user-defined macros.

%prep
%autosetup -n %{name}-%{pkgver}

%build
cmake -S . -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=%{_prefix}
cmake --build build -j%{_smp_build_ncpus}

%check
ctest --test-dir build --output-on-failure

%install
DESTDIR=%{buildroot} cmake --install build

%files
%license LICENSE LICENSES/*
%doc README.md CHANGELOG.md
%{_libdir}/fcitx5/libphoton-vnkey.so
%{_datadir}/fcitx5/addon/photon-vnkey.conf
%{_datadir}/fcitx5/inputmethod/photon-vnkey.conf
%{_bindir}/fcitx5-photon-vnkey-settings
%{_datadir}/applications/local.photon.VNKey.Settings.desktop
%{_datadir}/icons/hicolor/scalable/apps/local.photon.VNKey.Settings.svg
%{_datadir}/icons/hicolor/scalable/apps/photon-vnkey.svg
%{_datadir}/icons/hicolor/scalable/status/fcitx-photon-vnkey-gnome.svg

%changelog
* Sun Dec 27 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.7.0-1
- Redesign settings as a sidebar dialog and improve direct typing in Konsole, Wine, WordCraft, WPS, and xterm.js

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.6.0-1
- Share composition flags with the separately packaged native IBus engine.

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.5.3-1
- Correct modern and traditional tone placement for Telex and VNI.

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.5.2-1
- Harden GNOME Shell Overview search for Preedit mode, Escape passthrough, fast close reset, and canvasFallback guard

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.5.1-1
- Fix Vietnamese typing, Space, and BackSpace in GNOME Shell Overview search

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.5.0-1
- Defer ibus/dbus commits after BackSpace, fix Omnibox/Google Docs/Facebook, add 3-tab Settings, custom hotkeys, and Vim mode

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.4.0-1
- Add line history stack for multi-word BackSpace re-editing and guard Chromium focus bounce

* Sun Dec 20 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.3.0-1
- Add Auto mode, English auto-restore, Ctrl+Backspace word deletion, and Preedit reset commit

* Sat Dec 19 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.2.0-1
- Fix duplicate letters in GNOME Console on Wayland

* Sat Dec 19 2026 Photon VNKey <tienv2i@users.noreply.github.com> - 1.1.0~beta-1
- Release 1.1.0-beta with Control_L word break and multi-distro packaging
