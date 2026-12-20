Name: photon-vnkey-ibus
Version: %{photon_version}
Release: 1%{?dist}
Summary: Vietnamese Telex and VNI for IBus
License: GPL-3.0-or-later AND LGPL-2.1-or-later
URL: https://github.com/tienv2i/photon-vnkey
Requires: ibus >= 1.5.26, python3, python3-gobject, python3-dbus, gtk4, libadwaita
%global debug_package %{nil}

%description
Native IBus input engine for Vietnamese Telex and VNI.

%install
mkdir -p %{buildroot}
cp -a %{_sourcedir}/stage/usr %{buildroot}/

%files
/usr/share/doc/photon-vnkey-ibus/
/usr/libexec/ibus-engine-photon-vnkey
/usr/bin/ibus-photon-vnkey-settings
/usr/share/ibus/component/photon-vnkey.xml
/usr/share/applications/ibus-setup-photon-vnkey.desktop
/usr/share/glib-2.0/schemas/local.photon.VNKey.IBus.gschema.xml
/usr/share/icons/hicolor/scalable/apps/ibus-photon-vnkey.svg
