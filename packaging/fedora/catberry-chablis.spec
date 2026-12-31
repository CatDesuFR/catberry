Name:           catberry-chablis
Version:        %{pkgver}
Release:        %{pkgrel}%{?dist}
Summary:        Roblox launcher and settings for Sober
License:        LicenseRef-custom
URL:            https://github.com/CatDesuFR/catberry/tree/chablis
BuildRequires:  gcc-c++ make pkgconf-pkg-config glfw-devel mesa-libGL-devel libX11-devel libXrandr-devel wayland-devel
Requires:       curl
Suggests:       flatpak, xdg-utils, zenity

%description
Chablis launches Roblox through Sober and manages its settings and local
customization from a graphical workspace.

%build

%install
packaging/stage.sh "%{buildroot}"

%files
/usr/bin/catberry-chablis
/usr/share/applications/chablis.desktop
/usr/share/icons/hicolor/scalable/apps/chablis.svg
/usr/share/catberry-chablis
%doc /usr/share/doc/catberry-chablis/README.md
