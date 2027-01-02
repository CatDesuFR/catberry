Name:           catberry-olive
Version:        %{pkgver}
Release:        %{pkgrel}%{?dist}
Summary:        Olive, a launcher for your own copy of the game with skies, sounds, mods and themes
License:        GPL-3.0-or-later
URL:            https://github.com/CatDesuFR/catberry/tree/olive
BuildRequires:  make gcc-c++ pkgconf-pkg-config glfw-devel mesa-libGL-devel libX11-devel libXrandr-devel wayland-devel
Requires:       bash curl tar catberry
Recommends:     python3 cabextract winetricks (zenity or kdialog)

%description
The catberry olive command and its window. It installs an engine, starts the
game and changes its skies, sounds, mods, controls and looks. The game is not
included.

%build
make catberry-olive PREFIX=/usr CXXFLAGS="%{optflags}"

%install
make install PREFIX=/usr DESTDIR="%{buildroot}" CXXFLAGS="%{optflags}"

%files
/usr/bin/catberry-olive
/usr/share/catberry-olive
/usr/share/applications/catberry-olive.desktop
/usr/share/icons/hicolor/scalable/apps/catberry-olive.svg
%license /usr/share/licenses/catberry-olive/LICENSE
%doc /usr/share/doc/catberry-olive/README.md
