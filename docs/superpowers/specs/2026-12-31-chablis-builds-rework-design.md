# Chablis Builds Rework — Design

**Date:** 2026-12-31
**Status:** Proposed (awaiting approval)
**Supersedes:** the build-slot portion of `2026-12-24-chablis-design.md`

## Intent & why

Chablis saves "looks" in 5 fixed, unlabeled slots. The user wants many saved
**builds** they can see at a glance, keep organized by which game each is for, and
switch between — a loadout manager. Each build is classified by a game; its asset
pickers show only that game's assets, so a build stays coherent. Skies are
game-agnostic and available to every build. Per-game textures are added by Codex
into the existing overlay seam.

## Goals

- A browsable Builds list, up to **100** builds (hard cap).
- Create, rename, delete, select-and-launch a build.
- Each build carries a free-form **game** classification label.
- Asset pickers inside a build are filtered to the build's game; untagged/global
  assets always show; **skies always show** (never filtered).
- Existing 5-slot builds migrate in with nothing lost.
- A clean seam for Codex's per-game textures: this work defines the game tag + the
  filter; Codex supplies the textures.

## Non-goals

- No change to how a look is applied to Roblox — the existing legit overlay
  (mirror-and-shadow APK files + KTX sky, with backup/rollback) is untouched.
- Not building any texture/asset *import or replacement engine* — textures are
  Codex's, and the sky code already exists.
- The Fleasion pack browser (`packs.cpp`) stays **out** of the Builds flow; its own
  page is left as-is this round.

## Anti-goals (would make this a failure even if it "works")

- The game field driving any per-experience asset-ID swap, cache forge, or CDN
  replacement. Game is a pure classification label; it drives filtering only.
- Builds silently lost or corrupted on upgrade from the 5-slot format.
- Scanning 100 build files every frame.

## Constraints

- C++17; existing test harness (`CHECK` / `make test`). `gui/app.cpp` is not
  unit-tested — its changes are verified by compile + manual run.
- Build files keep the existing container: magic `CHABLIS-BUILD-1\n` + JSON header +
  encoded `UniversalPreset`. The preset payload format does not change.
- Builds live under `paths.data / "builds"` (shared across accounts, as today).
  Per-account builds are out of scope unless requested.
- `OverlayLock` + Sober-closed rules for apply/save are unchanged.

## Approaches

**Game classification source — chosen A:**
- **A — free-form / derived (chosen).** `game` is a free-text label on each build.
  The game picker offers games already seen (union of existing builds' games and
  assets' game tags) plus free entry. Assets carry an optional `game` tag; untagged
  means universal. No hardcoded registry; a new game needs no code change; Codex
  tags textures with any string.
- **B — fixed registry (rejected).** Ship a known games list; builds/assets pick
  from it. Rejected: every new game is a code/data edit and forces Codex onto fixed
  IDs — more coupling for no user benefit, since game is only a label.

**Storage shape — chosen per-build files with stable ids:**
- **Chosen.** Per-build file `builds/<id>.build`, `id` a short unique token; the
  header JSON gains `"game"`. An in-memory list (id/name/game from headers) is loaded
  once and refreshed on change — never per-frame. Legacy `slot-1..5.build` are
  migrated to ids on first run.
- **Rejected.** Bumping the fixed slot array to 100 — per-frame header scans, and
  gap/renumber awkwardness on create/delete.

## The design (what the builder implements)

### Data model
- `BuildSlot` gains `std::string game;` (≤ 64 bytes, printable; empty allowed =
  "Unclassified"). Keep `name` / `sound` / `placeId` / `look`.
- Header JSON gains `"game"`. `parseHeader` / `validBuild` accept it (empty allowed,
  >64 or non-printable rejected).
- `AssetTarget` gains `std::string game;` (empty = universal). The built-ins in
  `replaceableAssets()` stay `game=""`. Codex-added textures set `game`.

### Storage / migration (`build_slots.h/.cpp`)
- Files: `builds/<id>.build` (id = ~12 hex chars). Format unchanged otherwise.
- `listBuilds(paths) -> vector<BuildMeta{ id, name, game }>` — reads headers once.
- `readBuild(paths, id, BuildSlot&, error)`, `saveBuild(paths, id, build, sky, error)`
  (empty id = create a new id), `deleteBuild(paths, id, error)`.
- Cap: a create when ≥100 builds exist fails with a clear message.
- Migration: on first `listBuilds`, any legacy `slot-N.build` is renamed to
  `builds/<newid>.build` once (game defaults to ""); looks/names preserved.

### Filtering rule
- A build's asset pickers show `AssetTarget`s where
  `target.game.empty() || target.game == build.game`.
- Skies are never filtered.
- Game picker: a combo of the distinct non-empty games across builds + asset tags,
  plus a text field to enter a new one.

### GUI (Builds page in `gui/app.cpp`)
- A scrollable list of up to 100 builds: name + a game chip. Buttons: New (disabled
  at 100), Open, Launch; per row Rename / Delete / Duplicate.
- Editor for the open build: name, game picker, sky (universal), sound, and the
  game-filtered texture/asset section + universal skies.
- Reuses the existing `launch(..., &build->look)` path; no apply changes.

### Tests (TDD, data layer — not the GUI)
- `game` round-trips through the header; empty allowed; >64 rejected.
- 100-cap: 100 saved → the 101st create fails with a clear error; delete frees a slot.
- Migration: legacy `slot-N.build` become id builds; names and looks preserved.
- Filter: universal (`game=""`) shows in any build; a tagged target shows only on a
  matching build game; skies unaffected.

## Left to the builder

- The exact id scheme, the combo widget behavior, and row-layout polish.
- Whether a migrated legacy file is renamed in place (recommended: one copy) or
  copied then deleted.
