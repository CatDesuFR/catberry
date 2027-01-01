Name:           catberry-olive
Version:        %{pkgver}
Release:        %{pkgrel}%{?dist}
Summary:        Olive, a launcher for LarpCity with skies, sounds, mods, saves and themes
License:        GPL-3.0-or-later
URL:            https://github.com/CatDesuFR/catberry/tree/olive
BuildRequires:  make
Requires:       bash coreutils catberry
Suggests:       git rustup clang lld python3

%description
The catberry olive command, and the source changes and script that build
Olive into your own LarpCity folder. The game is not included.

%build

%install
packaging/stage.sh "%{buildroot}"

%files
/usr/bin/catberry-olive
/usr/share/catberry-olive
%license /usr/share/licenses/catberry-olive/LICENSE
%doc /usr/share/doc/catberry-olive/README.md
