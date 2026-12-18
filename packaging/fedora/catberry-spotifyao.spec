# Fedora package of catberry-spotifyao. Built by ci/build.sh on main:
#   rpmbuild -bb --build-in-place --define "pkgver X" --define "pkgrel N" packaging/fedora/catberry-spotifyao.spec
Name:           catberry-spotifyao
Version:        %{pkgver}
Release:        %{pkgrel}%{?dist}
Summary:        Import, SoundCloud, local songs and local edits for Spotify
License:        LicenseRef-custom
URL:            https://github.com/CatDesuFR/catberry/tree/spotifyao
BuildRequires:  gcc-c++ make
Requires:       catberry yt-dlp /usr/bin/ffmpeg /usr/bin/ffprobe

%description
Adds Import, SoundCloud links, local-only songs and local title/artist/cover
edits to the Spotify desktop app. Set up by: catberry install spotifyao

%build

%install
packaging/stage.sh %{buildroot}

%files
/usr/bin/catberry-spotifyao
%doc /usr/share/doc/catberry-spotifyao/README.md
