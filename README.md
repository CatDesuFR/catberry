# Olive

A launcher for [LarpCity](https://git.larpcity.xyz/larpcity/larp) for Linux and Windows, added to catberry. It replaces LarpCity's own launcher and adds to its program.

- **Skies:** your own six pictures, a zip with six (also one made for Roblox), or one panorama.
- **Sounds:** your own effects in place of the game's.
- **Mods:** `.larpmod` packs with code, files, sounds and a sky; order, settings and conflicts; loading into the running game; an SDK for C and C++.
- **Saves:** copies after each save of the game, and a timed autosave.
- **Themes:** six built in, and your own as CSS, with an editor.
- No 60 FPS limit, and more PC control settings in F10.

**Not yet tried with the real game:** skies, sounds, mod code, loading into the running game, and the autosave, which is off until you switch it on. Offline use only.

The game is not included, and neither are LarpCity's files. You need your own copy of the game.

## Install
1. `catberry login NAME` (new here? `catberry register NAME`), then `catberry activate KEY` with the key you were given.
2. `catberry install olive`, or press Install in the Catberry window.
3. Download LarpCity 1.4.3 from its [releases page](https://git.larpcity.xyz/larpcity/larp/releases): the FULL zip for your system. You do not have to unpack it.
4. `catberry olive run`, or Open in the Catberry window. Olive asks for LarpCity: choose the zip, choose its folder if it is unpacked already, or press **Find it for me**. It unpacks the zip to `Games/Larp` in your home folder, or where you say, and puts itself in.
5. On Linux the next step, **Necessities**, shows what LarpCity needs and installs what is missing.

Without a window: `catberry olive setup` finds LarpCity, `catberry olive setup ZIP` or `FOLDER` takes the one you name, and `catberry olive needs install` installs the necessities.

### What Necessities installs (Linux)
- umu-launcher 1.4.4 to `~/.local/bin`, when you have none
- GE-Proton11-20 (about 600 MB) to `~/.local/share/Steam/compatibilitytools.d`, when you have no Proton
- winetricks, cabextract and Python, through your package manager, which asks for your password (Debian has no winetricks unless `contrib` is on; the game can start without it)
- Proton's own folder for the game, with LarpCity's `linux/setup.sh`

The first two come from their projects' GitHub releases and are checked against fixed SHA-256 sums. On Windows nothing more is needed: the FULL zip has it all.

There are packages for Arch, Fedora, Debian 13, Ubuntu 26.04 and Windows 10/11. **The Windows version has been started under Wine only, not yet on a real Windows PC.**

To compile it yourself on Linux: `catberry olive build /path/to/Larp`. It says which programs it needs.

Installing an official LarpCity version over that folder takes Olive out again. The two replaced programs are kept as `*.original`.

## Files
- `olive.patch`: all changes to LarpCity at commit `64c1b7decf17` (v1.4.3)
- `build.sh`: fetches the source, adds the patch and builds
- `olive.cpp`: the command, tested by `make test`
- `packaging/files.sh`: builds the ready-made programs in the packages

Making mods and themes: `sdk/README.md` and `sdk/THEMES.md` in the Larp folder.

## Licence and credits
The key is asked for by catberry's install and open commands. Olive itself is free software: you may use, change and share its source under the GPL.

GPL-3.0-or-later, as LarpCity. Names and ids of script functions: NativeDB of [ScriptHook VI](https://github.com/modpapi/scripthook-vi), CC BY 4.0.
