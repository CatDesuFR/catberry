# Olive

A launcher for your own copy of the game, for Linux and Windows, added to catberry. It installs an engine that runs the game on a PC, starts it, and lets you change how everything looks, sounds and plays.

**The game is not included, and Olive does not download or unlock it.** You need your own copy. Offline use only.

| Page | What it does |
|---|---|
| **Play** | Installs and repairs everything, finds your game, starts it, shows its log |
| **Slots** | Up to 100 named setups: sky, sounds, mods, graphics, controls and looks |
| **Skies** | Five built in, or your own: a panorama, six pictures, or a zip with six |
| **Sounds** | Your own sounds in place of the game's |
| **Mods** | `.larpmod` packs with code, files, sounds and a sky; order, settings, conflicts; loading into the running game |
| **Graphics** | Presets for your card, any frame limit or none, every setting with a search |
| **Controls** | Keys, mouse and controller |
| **In-game** | Pointer, picture colours, F10 menu colours and size, skipping the intro |
| **Saves** | Copies after each save, putting one back, saving by itself |
| **Share** | Your setup as text or as a file; what you are given is shown before it changes anything |
| **Look** | Colours, font, sizes, corners, see-through panels, a picture behind it, where the bar is, which pages are shown; themes as CSS |

**Not tried yet:** the real game, and a real Windows PC. The Windows version was tested under Wine only. HUD, map, phone and loading pictures cannot be changed: they are in the game's closed files, which Olive does not open.

## Install
1. `catberry login NAME` (new here? `catberry register NAME`), then `catberry activate KEY` with the key you were given.
2. `catberry install olive`, or press Install in the Catberry window.
3. `catberry olive run`, or Open in the Catberry window.
4. Press **Install**, then choose your game, then press **Play**.

Coming from Olive 0.3 or LarpCity 1.4.3? Olive finds the folder you used. Press **Update**: settings, keys, mods, skies and saves stay.

### What Install gets
- The engine (36 MB) from Olive's release page
- The files for your graphics card from NVIDIA, AMD, Intel and Microsoft, under their own licences, which are shown first
- On Linux, when they are missing: umu-launcher 1.4.4, GE-Proton11-20 (about 600 MB), and winetricks, cabextract and Python through your package manager, which asks for your password

Every download is checked against a fixed SHA-256 sum, and goes on where it was when it is cut off. Everything is in `~/.local/share/catberry/olive` (Windows: `%LOCALAPPDATA%\catberry\olive`).

Without a window: `catberry olive install`, `catberry olive game FOLDER`, `catberry olive play`. `catberry olive help` lists the rest.

There are packages for Arch, Fedora, Debian 13, Ubuntu 26.04 and Windows 10/11.

## Build
- The launcher: `make`, needs GLFW 3 and a C++17 compiler. `make test` tests it, `make windows` needs MinGW-w64.
- The engine: `packaging/engine.sh OUT_FOLDER` fetches LarpCity at commit `64c1b7decf17` (v1.4.3), adds `olive.patch`, and builds `catberry-olive-engine.zip`. The launcher only installs the engine whose checksum is in `src/engine_file.h`, which that script writes.

Making mods: `sdk/README.md` in the engine's folder.

## Licence and credits
The key is asked for by catberry's install and open commands. Olive itself is free software: you may use, change and share its source under the GPL, version 3 or later.

The engine is a changed LarpCity, GPL-3.0-or-later; all changes are in `olive.patch`. Names and ids of script functions: NativeDB of [ScriptHook VI](https://github.com/modpapi/scripthook-vi), CC BY 4.0. Dear ImGui, JSON for Modern C++ and miniaudio: MIT. stb: public domain. Roboto: Apache 2.0.
