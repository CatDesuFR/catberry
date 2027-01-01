# catberry

`catberry` is one command for a set of input tools, on **Linux** and
**Windows 10/11**. This branch is the `catberry` command itself (version
1.5.0). Each tool lives on its own branch and is installed separately:

| Tool | Branch | Version | What it does |
| --- | --- | --- | --- |
| `catberry ac` | [`ac`](https://github.com/CatDesuFR/catberry/tree/ac) | 2.0.1 | Autoclicker: clicks, scrolls or presses a key at a set rate |
| `catberry mtools` | [`mtools`](https://github.com/CatDesuFR/catberry/tree/mtools) | 2.1.3 | Macro recorder, hotkey macros (`catberry -config`) and quick click |
| `catberry roofce` | [`roof-carton-engine`](https://github.com/CatDesuFR/catberry/tree/roof-carton-engine) | 1.2.8 | Roof Carton Engine: live wallpapers, clock and music widgets (Linux, Wayland) |
| `catberry cbmm` | [`cbmm`](https://github.com/CatDesuFR/catberry/tree/cbmm) | 1.1.12 | Catberry's Mod Menu for Geometry Dash (Geode): `catberry cbmm load` puts it into the game |
| `catberry vskm` | [`vskm`](https://github.com/CatDesuFR/catberry/tree/vskm) | 1.0.3 | Vencord plugins for Vesktop: `catberry vskm load NAME` (Linux) |
| — | [`spotifyao`](https://github.com/CatDesuFR/catberry/tree/spotifyao) | 1.1.2 | Spotify add-ons: import songs and SoundCloud links into playlists, local-only songs and edits, CSS themes; no commands, it starts with Spotify |
| `catberry chablis` | [`chablis`](https://github.com/CatDesuFR/catberry/tree/chablis) | — | Roblox launcher and settings for Sober (Linux) |
| `catberry olive` | [`olive`](https://github.com/CatDesuFR/catberry/tree/olive) | 0.3.0 | Launcher for LarpCity: skies, sounds, mods, save copies, themes |
| `catberry scan` | [`scan`](https://github.com/CatDesuFR/catberry/tree/scan) | 1.0.2 | PC check for cheats (Roblox, CS2, Easy Anti-Cheat games) with a signed report: `catberry scan roblox` (Windows) |

Install this launcher once; it then installs, updates and removes the tools.

## Install

### 1. The launcher

**CachyOS, Garuda and other Arch-based distros**

```bash
curl -LO https://github.com/CatDesuFR/catberry/releases/download/catberry-v1.5.0/catberry-1.5.0-1-x86_64.pkg.tar.zst && sudo pacman -U catberry-1.5.0-1-x86_64.pkg.tar.zst
```

**Fedora**

```bash
sudo dnf install https://github.com/CatDesuFR/catberry/releases/download/catberry-v1.5.0/catberry-1.5.0-1.fc44.x86_64.rpm
```

**Debian 13**

```bash
curl -LO https://github.com/CatDesuFR/catberry/releases/download/catberry-v1.5.0/catberry_1.5.0-1+debian13_amd64.deb && sudo apt install ./catberry_1.5.0-1+debian13_amd64.deb
```

**Ubuntu 26.04 or newer** (and distros built on it, like Linux Mint)

```bash
curl -LO https://github.com/CatDesuFR/catberry/releases/download/catberry-v1.5.0/catberry_1.5.0-1+ubuntu26.04_amd64.deb && sudo apt install ./catberry_1.5.0-1+ubuntu26.04_amd64.deb
```

**Windows 10/11**: download [`catberry-windows.zip`](https://github.com/CatDesuFR/catberry/releases/download/catberry-v1.5.0/catberry-windows.zip),
extract it and double-click `install.bat` (if Windows shows "Windows protected
your PC", click **More info** → **Run anyway**). It goes into
`%LOCALAPPDATA%\Programs\catberry`, which is added to your PATH; open a new
terminal afterwards.

All downloads, for every version: [Releases](https://github.com/CatDesuFR/catberry/releases).

### 2. The tools

```bash
catberry install ac          # the autoclicker
catberry install mtools      # the macro recorder
catberry install roofce      # the wallpaper manager (Linux, Wayland)
catberry install cbmm        # Catberry's Mod Menu for Geometry Dash
catberry install vskm        # Vencord plugins for Vesktop (Linux)
catberry install spotifyao   # Spotify add-ons (open Spotify as usual afterwards)
catberry install chablis     # Roblox launcher and settings for Sober (Linux)
catberry install scan        # PC check for cheats (Windows)
```

catberry picks the right package for your system and installs it with
pacman, dnf or apt (it asks for your password with `sudo`), or into the
catberry folder on Windows.

```
catberry install TOOL [VERSION]   install a tool, or another version of it (default: latest)
catberry install TOOL --reinstall install the same version again
catberry update [TOOL]            update everything installed (or one tool) to the newest version
catberry install catberry         update the launcher itself
catberry versions TOOL            list the published versions
catberry uninstall TOOL           remove a tool; you choose whether to keep its settings
catberry uninstall catberry       remove the launcher (and ac and mtools, which need it)
```

`catberry TOOL install`, `catberry TOOL uninstall`, `catberry TOOL versions` and
`catberry TOOL update` work too.

#Chablis installs from a published `chablis-v<VERSION>` release with a Linux package for your distro and a matching `SHA256SUMS`. Install Sober separately to launch Roblox. To restore Sober settings and assets before removing Chablis, run `catberry chablis undo` while Roblox is closed.

## Accounts and keys

Chablis and Olive need a Catberry account and a key; every other tool works without one.

```
catberry register NAME          make an account (Chablis accounts work here too)
catberry login NAME             log in
catberry logout                 log out
catberry whoami                 show your account with its code, such as alex#7F3K9QWX
catberry activate KEY           unlock chablis or olive
```

Send CatDesu what `catberry whoami` shows; the key you get back works for that account only. The Catberry window (`catberry -gui`) has the same: a login screen, and a field for the key on the tool's card. Accounts are kept on your PC, not on a server, so there is no password reset. `catberry chablis undo` and uninstalling work without a key.

The developer makes keys with `catberry key chablis NAME#CODE` or `catberry key olive NAME#CODE`. That takes the signing key in `~/.config/catberry/key-signing-key`, which is on the developer's PC only.

## Build it yourself (Arch-based)

Install what it needs:

```bash
sudo pacman -S --needed base-devel git cmake qt6-base qt6-multimedia qt6-multimedia-ffmpeg layer-shell-qt ffmpeg unzip
```

Then build and install each package (launcher first; skip the tools you don't want):

```bash
git clone -b main https://github.com/CatDesuFR/catberry.git catberry && (cd catberry/packaging/arch && makepkg -si)
git clone -b ac https://github.com/CatDesuFR/catberry.git catberry-ac && (cd catberry-ac/packaging/arch && makepkg -si)
git clone -b mtools https://github.com/CatDesuFR/catberry.git catberry-mtools && (cd catberry-mtools/packaging/arch && makepkg -si)
git clone -b roof-carton-engine https://github.com/CatDesuFR/catberry.git catberry-roofce && (cd catberry-roofce/packaging/arch && makepkg -si)
```

`cmake` and `qt6-base` are for ac, mtools and roofce; the multimedia,
layer-shell, `ffmpeg` and `unzip` packages are for roofce. Other systems: `make install`
on each branch (roofce builds with CMake and needs Qt 6).

### Linux permission (once)

The hotkeys and macro recording read the keyboard directly. Run this, then
log out and back in:

```bash
sudo usermod -aG input $USER
```

Not needed on Windows.

## Android

**catberry for Android** installs and updates Catberry's Mod Menu (cbmm) in
Geometry Dash **2.2074** on your phone, through the
[Geode launcher](https://geode-sdk.org/install) (64-bit phones). It also
checks for updates and shows the catberry creators.

Get `catberry-android.apk` from the
[`android-v1.0.0` release](https://github.com/CatDesuFR/catberry/releases/tag/android-v1.0.0) and
open it on the phone (allow installing apps from your browser or file
manager when Android asks). In the app, open **Tools**, tap **Choose Geode's
folder**, pick `Android/media/com.geode.launcher`, then **Install** cbmm.

The PC tools (spotifyao, vskm, ac, mtools, roofce, chablis, scan) are PC only.

## Use

### The window

Search for **Catberry** in the app menu or the taskbar search (Windows: the
Start menu), or run `catberry -gui`. It has three tabs:

- **Dashboard**: what's installed, updates (one click updates everything) and
  the latest releases.
- **Tools**: install, update, remove and open each tool; load or unload cbmm,
  turn vskm plugins on and off, and run the scan checks (Windows).
- **Creators**: the people behind catberry.

Every button runs the same `catberry` command you'd type, and shows its output.
On Linux, installing asks for your password in a system dialog (pkexec).

### Commands

```
catberry -help                  show the help
catberry -v                     print the versions of catberry and its tools
catberry -gui                   open the window

catberry ac gui                 open the autoclicker
catberry mtools gui             open the macro recorder
catberry -config NAME KEYS HOTKEY COUNT
                                save a hotkey macro, eg: -config EasyEdit E,LMB F6 1
catberry -configload NAME       start a saved macro in the background
catberry -configunload [NAME]   stop one loaded macro, or all of them
catberry -quickpick NAME HOTKEY [GAP_MS]
                                pick the points of a quick click, eg: -quickpick Farm F7 0.1
catberry -quickload NAME        start a saved quick click in the background
catberry -quickunload [NAME]    stop one loaded quick click, or all of them
catberry roofce gui             open the wallpaper manager (Linux, Wayland)
catberry cbmm load              put Catberry's Mod Menu into Geometry Dash (needs Geode)
catberry cbmm unload            take it out of Geometry Dash again
catberry cbmm status            show whether it is loaded
catberry cbmm -v                print the mod menu version
catberry vskm -list             list the Vencord plugins for Vesktop (Linux)
catberry vskm load NAME         switch a plugin on (MF, TS, ACA or OD)
catberry vskm unload NAME       switch it off (or: unload all)
catberry vskm -v                print the plugins' version
catberry chablis run            open Chablis (Linux)
catberry chablis launch         start Roblox through Sober
catberry chablis -v             show the Chablis version
catberry olive run              open Olive; the first time it asks for LarpCity
catberry olive setup [ZIP|FOLDER] set up LarpCity 1.4.3 (alone: finds it)
catberry olive needs install    install what LarpCity needs (Linux)
catberry olive use FOLDER       say where the Larp folder with Olive is
catberry scan GAME              PC check for cheats (Windows): GAME is roblox, cs2 or ezac
catberry scan verify FILE       check a results_scan_<id>.txt was not edited
```

`catberry -v` shows which tools are installed:

```
catberry 1.5.0
  ac      2.0.1
  mtools  2.1.3
  roofce  1.2.8
  cbmm    1.1.12
  vskm    1.0.3
  scan    1.0.2      (Windows only)
  spotifyao 1.1.2
```

`catberry ac ...` runs the `catberry-ac` program, `catberry mtools ...` (and
the `-config` and `-quick` commands) run `catberry-mtools`, and `catberry roofce ...` runs
`catberry-roofce`, `catberry cbmm ...` runs `catberry-cbmm`, `catberry vskm ...` runs `catberry-vskm`, and `catberry scan ...` runs `catberry-scan`. The launcher looks for them
next to itself first, then on your PATH. See each branch's README for how the
tools work.

## Build

| Target | Command | Output |
| --- | --- | --- |
| Linux program | `make` | `catberry` |
| Install on Linux | `make install` | `~/.local/bin/catberry` |
| Windows package | `make windows` | `dist/catberry-windows.zip` |
| Arch package | `cd packaging/arch && makepkg` | `catberry-1.5.0-1-x86_64.pkg.tar.zst` |
| Unit tests | `make test` | |
| Every package, tested and published | `ci/release-local.sh catberry` (or `ac`, `mtools`, `roofce`, `cbmm`, `vskm`, `scan`, `spotifyao`, `chablis`; podman) | a GitHub Release |
| install/uninstall on every distro | `ci/test-install-local.sh` (podman) | |

Ready-built downloads are on the [Releases](https://github.com/CatDesuFR/catberry/releases)
page, each with a `SHA256SUMS` file to check them against. The Windows
package is cross-compiled with MinGW-w64.
