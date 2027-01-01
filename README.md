# Olive

A launcher for [LarpCity](https://git.larpcity.xyz/larpcity/larp) on Linux, added to catberry. It replaces LarpCity's own launcher and adds to its program.

- **Skies:** your own six pictures or one panorama.
- **Sounds:** your own effects in place of the game's.
- **Mods:** `.larpmod` packs with code, files, sounds and a sky; order, settings and conflicts; loading into the running game; an SDK for C and C++.
- **Saves:** copies after each save of the game, and a timed autosave.
- **Themes:** six built in, and your own as CSS, with an editor.
- No 60 FPS limit, and more PC control settings in F10.

**Not yet tried with the real game:** skies, sounds, mod code, loading into the running game, and the autosave, which is off until you switch it on. Offline use only.

The game is not included, and neither are LarpCity's files. You need your own copy of the game.

## Install
1. Unpack LarpCity 1.4.3 for Linux from its releases page.
2. Build Olive into it: `./build.sh /path/to/Larp` (the script says what it needs)
3. `make install`
4. `catberry olive use /path/to/Larp`
5. `catberry olive run`

Installing an official LarpCity version over that folder takes Olive out again. The two replaced programs are kept as `*.original`.

## Files
- `olive.patch`: all changes to LarpCity at commit `64c1b7decf17` (v1.4.3)
- `build.sh`: fetches the source, adds the patch and builds
- `catberry-olive`: the command, tested by `make test`

Making mods and themes: `sdk/README.md` and `sdk/THEMES.md` in the Larp folder.

## Licence and credits
GPL-3.0-or-later, as LarpCity. Names and ids of script functions: NativeDB of [ScriptHook VI](https://github.com/modpapi/scripthook-vi), CC BY 4.0.
