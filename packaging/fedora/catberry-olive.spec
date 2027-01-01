Name:           catberry-olive
Version:        %{pkgver}
Release:        %{pkgrel}%{?dist}
Summary:        Olive, a launcher for LarpCity with skies, sounds, mods, saves and themes
License:        GPL-3.0-or-later
URL:            https://github.com/CatDesuFR/catberry/tree/olive
BuildRequires:  make gcc-c++
Requires:       bash catberry
# What the programs for your LarpCity folder need is not needed by this package.
%global __requires_exclude_from ^/usr/share/catberry-olive/.*$
%global __provides_exclude_from ^/usr/share/catberry-olive/.*$
Recommends:     python3 cabextract winetricks
Suggests:       git rustup clang lld

%description
The catberry olive command, and the programs it puts into your own LarpCity
1.4.3 folder. The game and LarpCity's other files are not included.

# The ready-made programs stay as they were built.
%global __strip /bin/true
%global __brp_mangle_shebangs_exclude_from ^/usr/share/catberry-olive/

%build
make catberry-olive CXXFLAGS="%{optflags}"

%install
packaging/stage.sh "%{buildroot}"

%files
/usr/bin/catberry-olive
/usr/share/catberry-olive
%license /usr/share/licenses/catberry-olive/LICENSE
%doc /usr/share/doc/catberry-olive/README.md
