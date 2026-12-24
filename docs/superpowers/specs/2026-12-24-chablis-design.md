# Chablis design

**A Roblox launcher and client-settings manager, as a catberry tool.**

## Intent and why

Chablis is a new catberry tool: a Roblox bootstrapper that is also a settings
client, in the spirit of Bloxstrap / Fishstrap on Windows and Sober / Vinegar
on Linux. It launches Roblox, applies the player's client settings
(FastFlags, textures, themes, framerate), and keeps them in place across
Roblox's own updates, which routinely overwrite them. It gives a casual
player a single friendly screen instead of hand-editing JSON that Roblox
rewrites behind them.

The user wants it installed and run the catberry way:

```
catberry install chablis
catberry chablis run
```

## Goals

- One window: Chablis logo on the left; **Launch** and **Settings** on the
  right; build and version pinned at the bottom.
- Launch Roblox and keep Chablis resident while it runs, re-applying settings
  after Roblox updates or overwrites them ("keeping the game alive").
- FastFlag injection: edit arbitrary flags, plus a built-in **Suggested** list
  of popular ones, each labelled with whether Roblox currently honours it.
- Framerate control, including a true uncap, gated behind a warning
  (see Anti-abuse and the uncap warning).
- Fleasion-style texture replacement: swap a game texture for an image you
  pick.
- CSS themes for Chablis's own UI, loaded from `.css` files.
- Shareable **setting strings**: export your config to one `chablis:` string;
  importing one shows a checklist of every setting it would change, each
  ticked, and nothing is applied until you confirm.
- Cross-platform: every platform catberry supports on desktop — Linux and
  Windows. **Android is out of scope** (Roblox's files are private there
  without root).

## Non-goals

- **No in-memory cheating, ESP, aimbot, script execution, or exploit runtime.**
  Chablis configures the client and launches it; it does not inject code into
  the running game beyond the one documented framerate write (below), and it
  ships no gameplay advantage.
- **No anti-cheat evasion.** Chablis does not attempt to hide any of its
  behaviour from Roblox's anti-cheat (Hyperion). The true uncap is done the
  ordinary, documented way and is openly detectable; the honest warning is the
  feature, not a cloak. (The user asked for "as undetectable as possible";
  building that was declined, and the user agreed to the honest version.)
- No account automation, no alt-management, no bypassing Roblox login.
- No Android build.

## Anti-goals (these would make it a failure even if it worked)

- Getting users banned by quietly doing something risky. Every ban-risk action
  is off by default and gated behind an explicit, plain-language warning.
- Silently applying an imported string. Import is always a reviewed checklist.
- Corrupting Roblox's or Sober's config so the game won't start. Chablis backs
  up any file it edits and writes valid JSON or nothing.

## Constraints (verified 2026-12-24)

- **Roblox FastFlag allowlist.** Since 2025-09-29 the Windows Roblox client
  reads only an allowlist of FastFlags from `ClientAppSettings.json` (18 flags
  at announcement: CSG LOD distances, texture-quality override, MSAA, DPI
  scale, graphics-API preference D3D11 / Vulkan / OpenGL, FRM quality / grass
  distances, grass reduced-motion). Every other flag is **ignored, with no
  penalty**. The list can change without notice. Studio is exempt; Chablis
  targets the player, so it is not.
  Source: https://devforum.roblox.com/t/allowlist-for-local-client-configuration-via-fast-flags/3966569
- **`DFIntTaskSchedulerTargetFps` is not on the allowlist.** The FPS cap can no
  longer be lifted through ClientAppSettings. The only way past it is writing
  the scheduler target in the running client's memory (what rbxfpsunlocker
  does) — detectable, and the basis of True Uncap below.
- **Linux = Sober.** Writing our own Android-runtime translation layer is out
  of reach; Chablis drives **Sober** (Flatpak `org.vinegarhq.Sober`), which
  runs Roblox natively **without Hyperion**. Config lives at
  `~/.var/app/org.vinegarhq.Sober/config/sober/config.json`; FastFlags go under
  the `"fflags"` key. Malformed JSON stops Sober launching, so edits are
  validated and backed up. Sober has no FPS key of its own.
  Source: https://vinegarhq.org/Sober/Configuration/index.html
- **Sober has no Hyperion**, so on Linux the framerate uncap carries no
  anti-cheat ban risk; on Windows it does. The warning text differs per
  platform accordingly.
- **catberry conventions.** `catberry install chablis` installs from branch
  `chablis`; `catberry chablis <args>` runs `catberry-chablis <args>`. Register
  in `src/tools.cpp` as `{"chablis", "catberry-chablis", "chablis"}` (grow
  `kTools` to 9). The tool lives on its own orphan branch with its own
  Makefile, packaging, README and changelog, like the other tools.
- **Commit identity** in catberry worktrees: `CatDesuFR`
  / `stefan.zara.tudor@gmail.com`. No Claude attribution. Publishing Chablis
  requires asking first (it's a new catberry tool, not roofce/vskm).

## Approaches considered

**Linux runtime — the "Android runtime translation" the user first asked for.**
1. *Write our own translation layer.* Rejected: this is the hardest part of
   Sober/Waydroid, years of work, and duplicates Sober exactly.
2. *Bundle/drive an Android emulator (Waydroid) + Roblox mobile APK.* Rejected:
   heavy, flaky, mobile client, and mobile has its own restrictions.
3. **Drive Sober (chosen).** Sober is the mature x86-64 Roblox-on-Linux runtime,
   free, no Hyperion, config is plain JSON with an `fflags` key. Chablis
   installs it if missing (`flatpak install flathub org.vinegarhq.Sober`),
   writes its config, and launches it. The user approved running Sober.

**Framerate uncap.**
1. *Highest in-game cap only.* Safe but tops out at ~240 and isn't a true
   uncap.
2. **True uncap by writing the scheduler target in the running client
   (chosen), gated by a warning.** On Linux (Sober, no Hyperion) this is
   low-risk; on Windows it is detectable and the warning says so. Done openly,
   no evasion. The user chose this.
3. *Memory uncap engineered to evade anti-cheat.* **Rejected / declined** — it
   is detection evasion against a security control, can't be done honestly, and
   is what actually triggers ban waves.

**UI toolkit.** Dear ImGui, matching the existing catberry PC GUI and roofce,
so one codebase builds on Linux and Windows with the look the other tools have.

**FastFlag strategy given the allowlist.** Chablis writes whatever flags you
set (so Suggested/legacy flags still work if Roblox re-allows them), but labels
each flag in the UI: **Honoured** (on the current allowlist), **Ignored by
Roblox** (not on it — set, but does nothing), or **Blocked** (known-abusive /
physics / network flags Chablis refuses to write). The allowlist is shipped as
data and refreshable.

## How it behaves

### The window
A single resizable window. Left: the Chablis logo. Right, stacked: a large
**Launch** button and a **Settings** button. Bottom strip: `Build <hash>` and
`Ver <x.y.z>`. Settings opens a tabbed panel (overlay or second view) with the
tabs below; Launch starts Roblox with the current config applied.

### Launch and "keeping the game alive"
On Launch, Chablis (1) applies the current settings to the platform target
(ClientAppSettings.json on Windows, Sober config on Linux), backing up what it
overwrites; (2) starts Roblox — Sober on Linux, the Roblox bootstrapper/player
on Windows, including `roblox://` / `roblox-player:` deep links so browser
"Play" works; (3) stays resident (tray on Windows, background on Linux) and
re-applies settings if Roblox updates or rewrites the config mid-session;
(4) stops watching when Roblox exits (configurable: close Chablis on leave, as
Sober's own `close_on_leave` does).

### Settings tabs
- **Framerate.** Off (Roblox default) / Cap at N / **True Uncap**. True Uncap is
  disabled until the warning (below) is accepted once.
- **FastFlags.** A searchable table of your flags (name, value, status label).
  Add/edit/remove. A **Suggested** section of popular flags you can toggle in,
  each pre-labelled Honoured/Ignored. Blocked flags can't be added; trying
  shows why.
- **Textures.** Pick a Roblox texture (from a known list / by path) and replace
  it with an image you choose (Fleasion-style). Replacements are re-applied
  after updates and listed so you can revert each.
- **Themes.** Load `.css` files from the Chablis themes folder to restyle
  Chablis's own UI; a switch per theme. (Themes style Chablis, not Roblox.)
- **Share.** **Export** writes one `chablis:` string of your current config to
  the clipboard/file. **Import** parses a string and opens a checklist of every
  setting it would change, each with a checkbox (all ticked by default);
  **Apply** changes only the ticked ones. Nothing is applied before Apply.

### Commands (also scriptable, matching the mockup's "customization commands")
- `catberry chablis run` — open the window.
- `catberry chablis launch` — apply settings and launch Roblox without the UI.
- `catberry chablis set <flag> <value>` / `unset <flag>` — edit a FastFlag.
- `catberry chablis fps <off|N|uncap>` — framerate (uncap prompts the warning
  on a TTY, or needs `--i-accept-ban-risk` non-interactively).
- `catberry chablis export` — print the setting string.
- `catberry chablis import <string>` — show the change checklist (interactive)
  or apply with `--yes`.
- `catberry chablis theme <file.css>` — load a theme.

### Anti-abuse and the uncap warning
- **Blocked flags.** Chablis ships a denylist of FastFlags that are known
  gameplay-abuse / physics / networking cheats and refuses to write them,
  explaining that they don't work and risk action. Everything Roblox already
  ignores is simply labelled Ignored.
- **True Uncap warning.** Before True Uncap can be enabled the first time,
  Chablis shows a blocking dialog the user must accept:
  - *Windows:* going past Roblox's frame cap modifies the running client;
    Roblox's anti-cheat can detect this and **ban your account**; Chablis does
    not hide it; the authors are **not responsible for bans**. Off until
    accepted.
  - *Linux (Sober):* Sober runs without Roblox's anti-cheat, so the risk is far
    lower, but the same "not responsible" line stands.
  - The acceptance is stored so it isn't nagged every launch, and the warning is
    re-shown if the user re-enables after disabling.

## What's left to the builder

- Exact Windows install-path discovery and deep-link registration (follow
  Bloxstrap's documented layout; reuse catberry's existing Windows install
  helpers where they fit).
- The precise scheduler-target write for True Uncap per platform (the
  rbxfpsunlocker technique on Windows; the equivalent for Sober's client on
  Linux), kept in one isolated module with the warning gate in front of it.
- The shipped Suggested list and Blocked denylist contents, and the allowlist
  data file + refresh source.
- The `chablis:` string format (versioned; human-inspectable before apply).
- Texture-replacement mechanics per platform (where Roblox keeps the texture
  assets, how replacements survive an update).
- Logo asset and the ImGui layout specifics to match the mockup.
