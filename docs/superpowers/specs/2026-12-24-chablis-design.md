# Chablis design

A Roblox launcher and settings app, as a catberry tool, for Linux and Windows.

Status: approved to plan on 2026-12-24. Replaces the earlier version of this file,
whose frame rate section was wrong (see "What changed").

## Intent

Bloxstrap-style launchers are Windows-only, and on Linux people edit Sober's
JSON by hand. Chablis is one friendly window for both: launch Roblox, pick a
look, share it as a string, and have it survive Roblox updates.

    catberry install chablis
    catberry chablis run

## Goals

- Home screen: logo on the left, Launch and Settings on the right, build and
  version at the bottom.
- Settings window laid out like the user's reference videos (sidebar, cards with
  switches, Save and Launch bar) with a white-wine look of its own.
- Custom sky, custom textures and cursors, re-applied after Roblox updates.
- Frame rate cap set to the highest value Roblox accepts, automatically.
- FastFlag editor with suggested flags and warnings.
- CSS themes, and `chablis:` strings with a checkbox per changed setting.

## Non-goals

- Reading or writing the memory of Roblox or Sober.
- Getting flags past Roblox's allowlist (what the reference app calls its "Fast
  Flag Injector").
- Hiding anything from Roblox, or decrypting its network traffic.
- A textureless look. The user finds it buggy and does not want it.
- Account manager (it would mean storing login cookies). Android.

## Facts (checked 2026-12-24)

"Local" means read from Sober 1.8.0's files on the user's PC.

- **FastFlags.** The player only honours Roblox's allowlist (18 flags when
  published on 2025-09-29); others are ignored without a penalty. Sober's docs
  say the same. `DFIntTaskSchedulerTargetFps` is not on it.
  https://devforum.roblox.com/t/allowlist-for-local-client-configuration-via-fast-flags/3966569
- **rbxfpsunlocker does not unlock the player.** v5.2, the last release, removed
  memory writing for the player; what remained was the FPS flag, which Roblox now
  ignores. Its README claims more than 240 FPS only in Studio.
  https://github.com/axstin/rbxfpsunlocker/releases/tag/v5.2
- **Sober's terms** forbid tools that "read or modify the memory of a running
  Sober process" to change intended behaviour or get around its measures. They
  also say accounts may be moderated for using Sober at all.
  https://sober.vinegarhq.org/notice.txt
- **Frame rate.** Roblox's own setting is `FramerateCap` in
  `GlobalBasicSettings_13.xml` (local: 240). Whether it accepts more than 240 is
  not tested.
- **Overlay (Linux).** Files in
  `~/.var/app/org.vinegarhq.Sober/data/sober/asset_overlay` replace the APK's
  `assets/` files at the next start; emptying it undoes everything.
  https://vinegarhq.org/Sober/Configuration/TipsAndTricks.html
- **Sky (local).** `assets/android/textures/sky/sky512_{bk,dn,ft,lf,rt,up}.tex`
  and `indoor512_*`. They are KTX 1 files, GL internal format 0x8D64 (ETC1), with
  mipmaps; `sky512` faces are 1024x1024, `indoor512` faces 512x512. Fleasion maps
  the Windows equivalents to `PlatformContent/pc/textures/sky/`.
- **Sounds (local).** The Android build contains no .ogg, .mp3 or .wav files.
  Gun and hit sounds are downloaded by each game, so files on disk cannot replace
  them.
- **Fleasion** (GPL-3.0) swaps downloaded assets with a local proxy that recovers
  Roblox's TLS session keys. Its README currently says "Roblox has patched
  Fleasion, and it currently does not work", with no date for the fix. Its
  repository bundles only empty placeholder sounds, not a sound pack.
  https://github.com/fleasion/Fleasion

- **66 Mods** (https://66-mods.com, confirmed by the user). A Windows-only launcher
  in closed beta with its own library of skies, textures and sounds. Its terms
  (marked "Draft for review", 2026-11-01) give a personal, non-transferable licence
  and forbid getting around sign-in or paid access. They do not allow another app to
  redistribute the library. It works by decrypting asset traffic with TLS secrets
  from the Roblox process, and says Roblox may restrict accounts for it.
- **Fleasion's community gallery** (https://github.com/fleasion/packs): 48 packs on
  2026-12-24, one JSON file each with `title`, `game`, `kind`, `creator`, `source`,
  `config` (a link) and sometimes `license`. 18 are presets built into Fleasion.
  Submitters confirm they made the pack or have permission. 13 state a licence,
  but that can be wrong: AbegAshford's skies are marked MIT while the README says
  the configs are collected from others and "none of them are made or owned by me".
- **Kenney** Impact Sounds (130 files) and Interface Sounds (100 files) are CC0.
- **66 MODS files on GitHub** (https://github.com/66buncer; the link to the site is
  not confirmed). Public RIVALS packs as Fleasion configs: `replacement_rules` with
  `name`, `replace_ids`, `mode: "cdn"` and a `cdn_url`. No licence. Magic Redux uses
  Thaumcraft art and sounds with permission given to 66 MODS only.
- **RIVALS uses its own sky**, by asset ID, which is why these packs need Fleasion.
  The file overlay is not expected to change the sky there.

## Approaches

**Linux runtime.** Own Android translation layer (years of work), an emulator
(heavy, flaky), or **Sober** (chosen by the user; already installed here).

**Frame rate.**
1. **Roblox's own cap at its maximum (proposed).** Test values above 240 first;
   if Roblox accepts them, offer them.
2. rbxfpsunlocker. Does nothing for the player any more.
3. Memory writing. On Windows it means defeating Roblox's anti-cheat; on Linux it
   breaks Sober's terms and risks the account. Not built.

**Sounds.**
1. **Work with Fleasion as a separate app (proposed).** Chablis links to its
   official download, opens it, and shows whether it currently works.
2. Build the same proxy into Chablis. It means decrypting Roblox's traffic, and
   Roblox has just blocked that. Not built.

**Built-in skies and sounds.**
1. **Community gallery, a small starter set and an importer (chosen by the user).**
   Chablis lists Fleasion's gallery live and downloads a pack from its creator's
   link when the user picks it. Only licensed files ship inside Chablis.
2. Ship 66 Mods content. Only with their written permission, saying which files, and
   not including third-party parts they cannot pass on. Ask them first.
3. Take files from their launcher or library. Not done: their terms do not allow it.

**Interface.** Dear ImGui, like catberry's window and roofce. ImGui has no CSS
engine, so themes use a documented subset: colours, corner radius, font size and
background image, as CSS variables.

## The window

**Home:** logo left; Launch and Settings right; `Build <hash>` and `Ver <x.y.z>`
at the bottom.

**Settings:** sidebar, one page of cards, and a bottom bar with Close, Save, and
Save and Launch.

| Page | What is on it |
| --- | --- |
| Launcher | Close on leave, start hidden, re-apply after updates |
| Mods | Sky, textures, cursor, community packs |
| Engine | FastFlag editor, suggested flags, presets, account warning |
| Global | Frame rate cap |
| Sounds | Fleasion: status, download page, open |
| Appearance | Theme, CSS folder |
| Share | Export and import strings |
| About | Versions, updates, licences |

Presets are Normal, Performance and High Quality. None removes textures.

**White wine look (default theme):** pale straw background, white cards, golden
Chardonnay accent for switches and the main button, vine green for "works", dark
olive text. The logo is an original wine glass mark.

## Behaviour

**Launch.** Apply settings, start Roblox (Sober on Linux, the installed player on
Windows), and stay open in the background until it closes. Every file is backed up
before the first change and written whole or not at all.

**Sky.** Choose six images or one panorama. Chablis keeps the original and builds
the six faces from it.
- Whenever Roblox's version changes, it reads the new build's sky files again
  (names, size, format), rebuilds the faces to match and re-applies them.
- If the format is one it does not know, it removes the custom sky, so Roblox shows
  its normal one, and says so. It cannot be promised never to break.
- It only shows in games that use Roblox's default sky. Games with their own sky
  keep it. The page says this.
- `FFlagDebugSkyGray` hides skies, so turning both on shows a warning.

**Packs.** Import shows the pack's name and source and a checkbox per rule.
- Sky faces, recognised by rule name, become a Chablis custom sky (games with
  Roblox's default sky).
- Sounds, textures and per-game skies are passed to Fleasion as its own config, and
  are marked "Needs Fleasion".
- Downloads are HTTPS only, limited in size, and must really be images or audio.
  Scripts in a pack are never run.

**FastFlags.** Each flag is marked Works, Ignored by Roblox, or Blocked. Blocked
covers known physics and network abuse flags: Chablis refuses them, says why, and
drops them from imported strings. Suggested flags come only from the allowlist. A
permanent notice on the page explains the account risk.

**Share.** Export makes one `chablis:` string of settings (no images, paths or
account data). Import lists every change with a checkbox and applies only the
ticked ones, after Apply. Strings are untrusted input: unknown keys are dropped and
values range-checked.

**Updates.** Chablis updates through catberry and refreshes its flag lists from
the catberry release. Sober updates through Flatpak, and only when the user agrees.

## Commands

    catberry chablis run | launch
    catberry chablis set FLAG VALUE | unset FLAG
    catberry chablis fps N|max
    catberry chablis sky FOLDER|IMAGE|off
    catberry chablis theme FILE.css
    catberry chablis export | import STRING [--yes]

## Order of work

1. Test on the user's PC: a sky through the overlay, and `FramerateCap` above 240.
2. Core and commands on Linux, then the window.
3. Windows.
4. Registration in `src/tools.cpp`, packaging and release (ask first).

## Skies and sounds

- **Community:** Fleasion presets and fan-made packs, filtered by game and kind, with
  creator, link and licence. Packs without a licence are hidden until the user turns
  on "Show packs with no stated licence".
- **Starter skies:** original ones only. Vineyard Sunset is made (source in
  `~/.local/share/catberry/chablis/skies/vineyard-sunset`).
- **Starter sounds:** hit, headshot, kill, click, win and lose, from Kenney's CC0 packs.
- **My files:** a private folder. Never uploaded, never put in a string.
- Every shipped file is listed in `assets/CREDITS.md` with source and licence.
- 66 Mods skies can join the starter set once there is written permission.

## Left to the builder

Windows install discovery, image to ETC1 conversion, the exact list of blocked
flags, the string encoding, and the final logo.

## What changed from the first version

- "True uncap" is gone. The first version said rbxfpsunlocker works on the Windows
  player and that memory writing under Sober was low risk. Both were wrong.
- The custom sky, sounds, page list and white-wine theme are new.
