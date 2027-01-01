# Chablis Saves Tab — Design

**Date:** 2027-01-01
**Status:** Proposed (awaiting approval)
**Supersedes:** the UX of `2026-12-31-chablis-builds-rework-design.md` (the
loadout-manager with game classification + 100-cap). Storage container and the
legit overlay apply path are reused, not replaced.

## Intent & why

The Builds tab became a loadout manager: per-game classification, filtered asset
pickers, a 100-slot cap. The user finds it heavier than they want. They want a
plain **Saves** tab: save the current config under a name, see a list, pick one
to make it active, then play. A named-preset picker, not a loadout manager.

## Goals

- A **Saves** tab replacing the Builds tab: a browsable list of named saves.
- **Save current** — snapshot the whole current config under a name.
- **Use** — load a selected save into the active config.
- **Launch** — play with the active config (the existing Launcher Play).
- Rename and delete a save.
- A Save captures **Everything** (the user's choice): the active settings
  (FPS, flags, sky, theme, packs, close-on-leave, show-unlicensed), the **look**
  (sky + UI-texture overlay snapshot), and the **sound** reference.
- Existing builds (and migrated legacy 5-slot looks) survive the change — nothing
  already saved is lost.

## Non-goals

- No change to how a look is applied to Roblox: the legit mirror-and-shadow APK
  overlay + KTX sky (with backup/rollback) is untouched.
- No in-game skin/asset injection, and no surfacing of game classification or
  per-game asset-picker filtering in the Saves UX (the storage field may remain
  for back-compat but is not shown or used).
- Not touching the Fleasion pack browser, Textures, Skins, or Sounds tabs.

## Anti-goals (failure even if it "works")

- Any per-experience asset-ID swap, cache forge, or CDN replacement. (Carried
  over from the builds-rework design; still firm.)
- A saved config silently lost or corrupted on upgrade from the builds/5-slot
  format.
- Re-reading save files every frame.

## Constraints

- C++17; existing `CHECK` / `make test` harness. `gui/app.cpp` is not unit-tested;
  its changes are verified by compile + manual run + review.
- Reuse the existing save container: magic header + JSON + encoded
  `UniversalPreset`. The preset payload format does not change.
- Saves live under `paths.data / "builds"` (shared across accounts, as today).
  Per-account saves are out of scope unless requested.
- `OverlayLock` + Sober-closed rules for apply are unchanged.

## Approaches

**Chosen — rework Builds into Saves in place.** Keep the tested storage layer
(`listBuilds`/`readBuild`/`saveBuild`/`deleteBuild` + legacy migration); extend the
slot to also embed the active `Settings`; reshape the page into Save-current /
list / Use / Launch; remove the game label, filter, and cap messaging from the UX.
Lowest risk, reuses the migration, no data loss.

**Rejected — new standalone saves subsystem + delete builds storage.** Cleaner on
paper but discards tested storage and the legacy migration for no behavior the user
would notice, and risks losing existing saved looks.

## The design (what the builder implements)

### What a Save captures
1. **Settings** — the full active `Settings` struct (fps, flags, sky, theme,
   packs, closeOnLeave, unlicensed), serialized into the save's header JSON under a
   new `"config"` object.
2. **Look** — the `UniversalPreset` snapshot (sky + supported UI-texture overlay),
   captured exactly as `saveBuild` does today via `UniversalPreset::capture`.
3. **Sound** — the existing `sound` reference string.

(`game` and `placeId` are no longer written by the Saves UX. Old files that carry
them still read fine; the fields are ignored.)

### Flow / behavior
- **Save current:** prompt for a name, then snapshot (1)+(2)+(3) from the live
  state into a new save (empty id = create).
- **Use `<save>`:** load the save's `Settings` into `g_edit` / `g_saved` (the active
  config), after the existing `autosave()` persists the outgoing profile — so no
  unsaved edits are lost. The save's look + sound are **staged for the next
  Launch**, matching today's build-launch path (`launch(…, &slot->look)`); Use
  itself performs no overlay write, so it is instant and safe while Sober is open.
- **Launch:** the existing Launcher Play applies the active config + the staged
  look + sound. Unchanged apply path.
- **Rename / Delete:** per-row, as today.

**Decisions I made (call out for veto):**
- *Look applied at Launch, not at Use* — reuses the tested, Sober-closed apply path
  and keeps Use instant. (Matches current build behavior.)
- *Use overwrites the active config* — that is the point of "use what you select";
  autosave protects the prior state.
- *Saves stay shared across accounts* — matches today's storage; a named preset is
  account-independent.
- *Keep the existing 100 file cap* as a silent guard (no prominent "X / 100"
  copy); creating past it fails with a clear message.

### Storage / migration (`build_slots.h/.cpp`)
- Add a serialized `Settings config` to the slot header JSON under `"config"`;
  `parse`/`validate` accept it (absent = defaults, for old files).
- `listBuilds`/`readBuild`/`saveBuild`/`deleteBuild` and the legacy `slot-N`
  migration are otherwise unchanged. `saveBuild` gains the config payload.
- `BuildMeta` drops `game` from what the UX consumes (field may remain, unused).

### GUI (`gui/app.cpp`)
- Rename the page/tab **Builds → Saves**; update `Page`, `kPages`, `kPageIcons`,
  the sidebar entry, and copy.
- List: save name (+ a short summary line, e.g. sky + FPS) with Use / Rename /
  Delete per row, and a **Save current config** action at top.
- Remove the game chip, game picker, and per-game asset filtering from this page.

### Tests (TDD, data layer — not the GUI)
- `config` round-trips through the header (fps/flags/sky/theme/packs/flags bools).
- A save with no `config` (old file) reads back as default `Settings`, look intact.
- Legacy `slot-N.build` still migrates; name + look preserved; config defaults.
- Save-then-read preserves look + sound + config together.

## Left to the builder

- The exact `config` JSON shape (reuse settings.json's own serialization helpers).
- The list-row summary wording and layout polish.
- Whether Rename is inline or a small dialog.
