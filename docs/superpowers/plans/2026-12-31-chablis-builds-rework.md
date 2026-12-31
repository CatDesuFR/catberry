# Chablis Builds Rework Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace Chablis's 5 fixed build slots with a browsable list of up to 100 game-classified builds, filtering each build's asset pickers by its free-form game while keeping skies universal.

**Architecture:** A build stays a snapshot of the overlay look (`UniversalPreset`), stored one file per build under `builds/<id>.build`. The data layer moves from slot-index to stable id, gains a free-form `game` label, migrates the legacy 5 slots, and caps at 100. `AssetTarget` gains a `game` tag (built-ins universal) with a pure filter helper. The GUI reworks the Builds page into a list + per-build editor whose "open build" carries the game that filters the texture picker. The overlay apply/capture path (`assets.cpp`, `preset.cpp`, `sky.cpp`, `OverlayLock`) is untouched.

**Tech Stack:** C++17, nlohmann::json (`safejson.h`), Dear ImGui (gui/app.cpp), custom test harness (`CHECK` / `make test`).

**Spec:** `docs/superpowers/specs/2026-12-31-chablis-builds-rework-design.md`

## Global Constraints

- Game is a pure classification label: it drives filtering only. No asset-ID, cache, or CDN swap; no Fleasion import. The overlay apply/capture mechanism does not change.
- The Fleasion pack browser (`packs.cpp`) stays out of the Builds flow; its page is left as-is.
- Build files keep the container `CHABLIS-BUILD-1\n` + JSON header + encoded `UniversalPreset`. The preset payload format does not change.
- Builds live under `paths.data / "builds"` (shared across accounts, as today).
- Hard cap: **100** builds. `game` ≤ 64 bytes, printable (same rule as names); empty allowed (= "Unclassified").
- A build id is exactly 12 lowercase hex chars; any id read from a filename or caller is validated against `^[0-9a-f]{12}$` before use (no path traversal).
- `gui/app.cpp` is not in the test build — GUI changes are verified by compile + manual run, not unit tests.
- Commit as CatDesuFR (noreply email); no Claude/Anthropic attribution.

## Review Focus

- A corrupt or partial legacy `slot-N.build` during migration must not lose other builds or crash — it is skipped, the rest migrate.
- The 100→101 boundary: the 101st create fails with a clear message; deleting a build frees a slot for a new create.
- A build whose `game` matches no asset tag still works and shows only universal assets (and all skies).
- Odd `game` strings: 64-byte boundary, embedded spaces, trailing spaces, non-ASCII bytes — accepted/rejected consistently with the name rule.
- Two builds with the same name are distinct — list and selection key on id, never name.

---

### Task 1: Build data layer — game field, id storage, migration, 100-cap

**Files:**
- Modify: `src/build_slots.h`, `src/build_slots.cpp`
- Test: `tests/test_build_slots.cpp`

**Interfaces:**
- Consumes: `UniversalPreset` (`preset.h`), `OverlayLock` (`launch.h`), `parseUntrusted`/`readFile`/`writeFile` (`safejson.h`).
- Produces:
  - `struct BuildSlot { std::string name, sound, placeId, game; UniversalPreset look; };`
  - `struct BuildMeta { std::string id, name, game; };`
  - `std::vector<BuildMeta> listBuilds(const Paths&);` (runs one-time legacy migration, sorted oldest-first)
  - `bool readBuild(const Paths&, const std::string &id, BuildSlot&, std::string &error);`
  - `bool saveBuild(const Paths&, std::string &id, const BuildSlot&, const std::string &sky, std::string &error);` (empty `id` → create, assigns a new id; fails if a create would exceed 100)
  - `bool deleteBuild(const Paths&, const std::string &id, std::string &error);`
  - `inline constexpr int kMaxBuilds = 100;`
  - The slot-index API (`readBuildSlot`/`saveBuildSlot`/`buildSlotName`/`kBuildSlots`) is removed.

**Note:** `gui/app.cpp` still calls the old slot API and will not compile against the new API until Task 3. `make test` does not compile `gui/app.o`, so Task 1's test gate stays green; the full `make` (program link) is expected to fail between Task 1 and Task 3 and is restored in Task 3 / Final verification. First grep for `readBuildSlot|saveBuildSlot|buildSlotName|kBuildSlots` to find every caller to migrate.

- [ ] **Step 1: Write failing test — `game` round-trips and validates**

```cpp
// in testBuildSlots(): save a build with game="RIVALS", read it back
std::string id;                 // empty => create
build.name = "Morning"; build.game = "RIVALS";
CHECK(saveBuild(p, id, build, "", error));          // id now set
CHECK(readBuild(p, id, read, error) && read.game == "RIVALS");
build.game = std::string(65, 'x');                   // > 64 bytes
std::string id2;
CHECK(!saveBuild(p, id2, build, "", error));         // rejected
```

- [ ] **Step 2: Run `make test` — expect FAIL** (no `game` field / `saveBuild` undefined).

- [ ] **Step 3: Implement the model + id storage.** Add `game` to `BuildSlot` and to the header JSON (`"game"`, empty allowed, validated like `name`). Store at `builds/<id>.build`; `saveBuild` with empty id generates a 12-hex id from a CSPRNG; validate ids with `^[0-9a-f]{12}$`. Enforce `kMaxBuilds` on create. Keep capture/apply via `UniversalPreset` exactly as today.

- [ ] **Step 4: Run `make test` — expect PASS.**

- [ ] **Step 5: Write failing tests — 100-cap, delete, migration**

```cpp
// cap: fill to 100, 101st create fails, delete frees one
for (int i = 0; i < kMaxBuilds; ++i) { std::string nid; build.name="B"+std::to_string(i); CHECK(saveBuild(p,nid,build,"",error)); }
std::string over; CHECK(!saveBuild(p, over, build, "", error));         // 101st
CHECK(deleteBuild(p, listBuilds(p).front().id, error));
std::string ok; CHECK(saveBuild(p, ok, build, "", error));              // now fits
// migration: a legacy slot file becomes a build
CHECK(writeFile(p.data/"builds/slot-1.build", /* valid CHABLIS-BUILD-1 payload */ legacy));
auto metas = listBuilds(p);
CHECK(std::any_of(metas.begin(), metas.end(), [](auto&m){return m.name=="Legacy";}));
CHECK(!fs::exists(p.data/"builds/slot-1.build"));                        // renamed in place
// corrupt legacy file is skipped, not fatal
CHECK(writeFile(p.data/"builds/slot-2.build", "CHABLIS-BUILD-1\n{bad"));
CHECK(listBuilds(p).size() >= 1);                                        // no crash, others survive
```

- [ ] **Step 6: Run `make test` — expect FAIL.**

- [ ] **Step 7: Implement `listBuilds` + migration + `deleteBuild`.** `listBuilds` scans `builds/*.build`; on first run renames each valid legacy `slot-N.build` to a new `<id>.build` (game="") ordered by N, skipping unreadable ones. Reads headers only for metas. Sort oldest-first (by file mtime or an ascending stored order).

- [ ] **Step 8: Run `make test` — expect PASS.**

- [ ] **Step 9: Commit**

```bash
git add src/build_slots.h src/build_slots.cpp tests/test_build_slots.cpp
git commit -m "Chablis builds: game field, id storage, migration, 100-build cap"
```

---

### Task 2: Game tag on assets + filter helper

**Files:**
- Modify: `src/assets.h`, `src/assets.cpp`
- Test: `tests/test_assets.cpp` (create if absent; else the existing assets test)

**Interfaces:**
- Consumes: nothing from Task 1.
- Produces:
  - `struct AssetTarget { std::string id, title, about, apkPath, game; };` (`game` empty = universal)
  - `std::vector<AssetTarget> assetsForGame(const std::string &game);` — returns every target whose `game` is empty or equals `game`.

- [ ] **Step 1: Write failing test**

```cpp
// built-ins are universal: present for any game
auto any = assetsForGame("RIVALS");
CHECK(std::any_of(any.begin(), any.end(), [](auto&t){ return t.id=="cursor"; }));
// a game-tagged target shows only on its game (simulate by checking the predicate
// against a constructed AssetTarget, since built-ins are all universal today)
AssetTarget t{"x","X","", "content/x.png", "RIVALS"};
CHECK( inGame(t, "RIVALS") && !inGame(t, "OtherGame") && inGame({ .game="" }, "anything") );
```

- [ ] **Step 2: Run `make test` — expect FAIL.**

- [ ] **Step 3: Implement.** Add `game` to `AssetTarget` (built-ins in `replaceableAssets()` keep `game=""`). Add a small pure predicate `bool inGame(const AssetTarget&, const std::string&)` and `assetsForGame` built on it.

- [ ] **Step 4: Run `make test` — expect PASS.**

- [ ] **Step 5: Commit**

```bash
git add src/assets.h src/assets.cpp tests/test_assets.cpp
git commit -m "Chablis assets: per-game classification tag and filter helper"
```

---

### Task 3: Builds page rework (GUI)

**Files:**
- Modify: `gui/app.cpp`

**Interfaces:**
- Consumes: Task 1 (`listBuilds`/`readBuild`/`saveBuild`/`deleteBuild`/`BuildMeta`/`kMaxBuilds`) and Task 2 (`assetsForGame`).
- Produces: no new public interface (GUI only).

- [ ] **Step 1: Replace slot state with a build list.** Swap `g_slotIndex`/`g_slotNames[kBuildSlots]` for a cached `std::vector<BuildMeta> g_builds` (refreshed from `listBuilds` on page open and after any save/delete) and an "open build" context `{ std::string id; std::string game; }`. Add `char g_buildGame[65]`.

- [ ] **Step 2: List UI.** In `pageBuilds`, render a scrollable list of `g_builds` (name + game chip). Buttons: **New** (disabled when `g_builds.size() >= kMaxBuilds`), **Open**, **Launch**; per row **Rename**, **Delete** (confirm), **Duplicate**. All keyed on `BuildMeta::id`.

- [ ] **Step 3: Editor + game picker.** When a build is open, show name, a **game** combo (distinct non-empty games from `g_builds` + `assetsForGame("")` tags, plus an InputText to type a new one → `g_buildGame`), sky (universal), sound/place (existing `showSoundAndPlace`), and the texture section driven by `assetsForGame(openGame)` instead of `replaceableAssets()`. Save via `saveBuild` (open id, or empty to create); Launch via the existing `launch(..., &build->look)` path.

- [ ] **Step 4: Verify build.** `make` (program builds clean, no warnings). Manual smoke per `CHABLIS_PAGE=Builds` / CLI where possible; confirm: create to 100 then New disabled; game filters the texture list (add a temporary game-tagged target to confirm, then remove); skies unaffected; delete frees a slot; migrated legacy builds appear.

- [ ] **Step 5: Commit**

```bash
git add gui/app.cpp
git commit -m "Chablis builds: 100-build list with per-game editor and filtered assets"
```

---

## Final verification

- [ ] `make test` green (full suite).
- [ ] `make` builds the program clean.
- [ ] Legacy data: a tree with old `slot-N.build` files opens with those builds present and launchable.

## Self-review notes

- Spec coverage: 100-cap (T1), game label (T1), game-filtered pickers + universal skies (T2+T3), migration (T1), list UI (T3), Codex texture seam = `AssetTarget.game` + `assetsForGame` (T2). Fleasion/packs untouched; apply path untouched — matches non-goals.
- Review Focus items each have a test or a manual check in the owning task.
- Tasks 1 and 2 are independent; Task 3 depends on both.
