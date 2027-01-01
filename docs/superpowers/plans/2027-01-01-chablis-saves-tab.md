# Chablis Saves Tab Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the Builds card with a dedicated **Saves** tab where a named save captures the full active config + look + sound, and can be loaded ("Use") and launched.

**Architecture:** Reuse the existing build-slot storage container and the legit overlay apply path. Extend the slot header with a serialized `Settings` (`config`). Data layer is TDD; the GUI (a new `Page::Saves`, reshaped from `pageBuilds`) is verified by compile + manual run + review, as the rest of `gui/app.cpp` is.

**Tech Stack:** C++17, nlohmann::json, ImGui, existing `CHECK`/`make test` harness.

**Spec:** `docs/superpowers/specs/2027-01-01-chablis-saves-tab-design.md`

## Global Constraints

- C++17. `gui/app.cpp` is NOT in the test binary — its changes are verified by `make` (program) + `./catberry-chablis --version` smoke + code review, never `make test`.
- Commit identity: `git -c user.name=CatDesuFR -c user.email=264607571+CatDesuFR@users.noreply.github.com`.
- Reuse the build container: magic `CHABLIS-BUILD-1\n` + JSON header + encoded `UniversalPreset`. The preset payload format does not change; the header gains one key (`"config"`).
- No per-experience asset-ID swap, cache forge, CDN replacement, or in-game skin injection. The overlay apply path (`startLaunch`/`launch`/`UniversalPreset`) is untouched.
- Saves stay under `paths.data / "builds"`, shared across accounts (as today).
- Do not bump the version or publish in this plan — that is a separate step the user gates.

## Review Focus

- **Old save file with no `config` key** (every pre-existing build) must read back as default `Settings` with its look intact — not fail to load. → Task 1 test.
- **A `config` carrying an invalid/unknown FastFlag value** must drop that flag (like `loadSettings`), not reject the whole save. → Task 1 test.
- **`config.fps` out of `[kMinFps,kMaxFps]`** must fall back to the default, not pass through. → Task 1 test.
- **sky, theme, packs, and the boolean flags** (not just fps) must all round-trip through a save. → Task 1 test.
- **Legacy `slot-N.build` migration** must still work with the new code: name + look preserved, `config` defaulted. → Task 1 test.
- (GUI, manual/review) **Use overwrites the active config**, and `autosave()` runs first so prior unsaved edits are not lost; **Save current** captures the live `g_edit`, not a stale copy.

---

### Task 1: Embed `Settings` in build slots (data layer, TDD)

**Files:**
- Modify: `src/settings.h`, `src/settings.cpp` (add JSON (de)serialization helpers; refactor load/save to use them)
- Modify: `src/build_slots.h` (include settings; add `config`), `src/build_slots.cpp` (read/write `"config"`)
- Test: `tests/test_build_slots.cpp` (extend `testBuildSlots`)

**Interfaces:**
- Produces:
  - `nlohmann::json settingsToJson(const Settings &s);` — the object `{fps,flags,sky,theme,packs,closeOnLeave,unlicensed}` (the same fields `saveSettings` writes today).
  - `Settings settingsFromJson(const nlohmann::json &j);` — applies the same field validation as `loadSettings` (fps range check; per-flag `checkFlag`; type checks); missing/invalid fields keep defaults. A non-object yields defaults.
  - `struct BuildSlot` gains `Settings config;` (after `look`).
- Consumes: existing `checkFlag`, `kMinFps`, `kMaxFps`, `parseUntrusted`.

- [ ] **Step 1: Write failing tests** in `tests/test_build_slots.cpp` (inside `testBuildSlots`), using the existing `TempDir`/`Paths` setup already in that file:

```cpp
// settingsToJson/settingsFromJson round-trip
Settings s; s.fps = 120; s.sky = "builtin:aurora"; s.theme = "dark";
s.packs = {"p1","p2"}; s.closeOnLeave = false; s.unlicensed = true;
s.flags["FFlagDebugA"] = "true";
Settings back = settingsFromJson(settingsToJson(s));
CHECK(back.fps == 120);
CHECK(back.sky == "builtin:aurora");
CHECK(back.theme == "dark");
CHECK(back.packs.size() == 2);
CHECK(back.closeOnLeave == false);
CHECK(back.unlicensed == true);
CHECK(back.flags.size() == 1);

// missing keys -> defaults; out-of-range fps -> default; bad flag dropped
Settings d = settingsFromJson(nlohmann::json::object());
CHECK(d.fps == Settings{}.fps);
CHECK(d.sky.empty());
nlohmann::json bad = {{"fps", 999999}, {"flags", {{"NotAFlag", "x"}}}};
Settings e = settingsFromJson(bad);
CHECK(e.fps == Settings{}.fps);   // clamped back to default
CHECK(e.flags.empty());           // unknown flag dropped

// BuildSlot.config survives save -> read
BuildSlot b; b.name = "Cfg save"; b.sound = "local:hit.wav"; b.config = s;
std::string id, err;
CHECK(saveBuild(paths, id, b, s.sky, err));
BuildSlot got;
CHECK(readBuild(paths, id, got, err));
CHECK(got.config.fps == 120);
CHECK(got.config.sky == "builtin:aurora");
CHECK(got.config.theme == "dark");
CHECK(got.config.closeOnLeave == false);
CHECK(got.sound == "local:hit.wav");  // look+sound still intact
```

- [ ] **Step 2: Run tests, verify they fail**
Run: `make test 2>&1 | tail -5`
Expected: FAIL — `settingsToJson`/`settingsFromJson` undeclared, and `config` missing from `BuildSlot`.

- [ ] **Step 3: Add the helpers in `src/settings.h` + `src/settings.cpp`**
Declare both in `settings.h`. In `settings.cpp`, implement `settingsFromJson` by moving the field-parsing block of `loadSettings` (the `fps`/`flags`/`packs`/`str`/`flag` logic, lines ~41-55) into it, and have `loadSettings` call `settingsFromJson(j)` after its object/damaged checks. Implement `settingsToJson` as the object `saveSettings` builds (lines ~115-116) and have `saveSettings` use it. Keep the damaged-file fallback and `fromSober` path in `loadSettings` unchanged.

- [ ] **Step 4: Thread `config` through `build_slots`**
In `build_slots.h`: `#include "settings.h"`; add `Settings config;` to `BuildSlot`. In `build_slots.cpp`: `parseHeader` sets `build.config = settingsFromJson(fields.contains("config") ? fields["config"] : nlohmann::json::object());`. `saveBuild` adds `{"config", settingsToJson(build.config)}` to `fields`. `validBuild` is unchanged (config is always valid post-parse).

- [ ] **Step 5: Run tests, verify they pass**
Run: `make test 2>&1 | tail -5`
Expected: PASS — `tests: ... checks passed`, count up from the prior 1455.

- [ ] **Step 6: Commit**
```bash
git add src/settings.h src/settings.cpp src/build_slots.h src/build_slots.cpp tests/test_build_slots.cpp
git -c user.name=CatDesuFR -c user.email=264607571+CatDesuFR@users.noreply.github.com commit -m "Chablis: save the full config inside a build slot"
```

---

### Task 2: Saves tab in the GUI (compile + manual + review)

**Files:**
- Modify: `gui/app.cpp`

**Interfaces:**
- Consumes: `BuildSlot.config` (Task 1), `settingsToJson`/`settingsFromJson`, existing `saveBuild`/`readBuild`/`deleteBuild`/`listBuilds`, `startLaunch`, `g_launchBuild`/`g_launchBuildId`, `screenSettings`'s "Review launch" popup (fires whenever `g_launchBuild` is set), `autosave()`, `save()`, `g_edit`/`g_saved`.

- [ ] **Step 1: Add the `Saves` page**
Insert `Saves` into the `Page` enum immediately after `Launcher`. Add `"Saves"` to `kPages` (after `"Launcher"`) and a matching icon to `kPageIcons` (reuse `IPlay` or `IPicture`) at the same position. Add `Saves` to a `sidebarGroup` — put it in the `"Roblox"` group: `sidebarGroup("Roblox", {Launcher, Saves, Games, Global, Engine});`. Add `case Saves: pageSaves(); break;` to the page switch.

- [ ] **Step 2: Remove the builds card from the Launcher**
Delete the `pageBuilds();` call at the end of `pageLauncher()` (the card moves to its own tab).

- [ ] **Step 3: Reshape `pageBuilds` into `pageSaves`**
Rename `pageBuilds` → `pageSaves`. Remove the game input, the "Pick a game" combo, the `assetsForGame(g_buildGame)` filter (use `replaceableAssets()` for the "Current setup" texture list instead), and the "X / 100" counter copy (keep the silent cap behavior in `saveBuild`). Update the heading to "Saves" and the intro copy to describe save/use/play.
- **Save current config:** the save button sets `build.config = g_edit` before calling the save job (extend `saveSelectedBuild` to populate `build.config = g_edit`).
- **Per row:** `Use`, `Rename` (reuse the existing open-for-edit name flow or a small inline rename), `Delete`. Show `name` + a one-line summary (e.g. `"%d FPS · %s"` with `skyTitle(meta.config.sky)`).
- **Use(id):** load the slot in a job (like `openBuildForReview`), and on completion: call `autosave()`, then `g_saved = g_edit = slot->config;`, then `save();`, set `g_buildSound = slot->sound;`, and set `g_launchBuild = slot; g_launchBuildId = id;` so the footer's "Review launch" popup opens for Confirm-and-play. (If the async SlotDone handler at ~2748 is the natural place, add a flag on the job to mark "use" vs "edit" and apply the config load there.)

- [ ] **Step 4: Surface `config` in the list meta**
Add `Settings config;` to `BuildMeta` and set it in `listBuilds` from the parsed header (`readMeta` already fills `meta.config` via `parseHeader`). This lets the row summary show fps/sky without a full `readBuild`.
(Record as a Task-1-touching change if done here; keep it in `build_slots` with its own assertion if you prefer — either is fine, note it in the ledger.)

- [ ] **Step 5: Build the program and smoke it**
Run: `touch src/cli.cpp && make 2>&1 | grep -iE "error:|app\.cpp" | head; ./catberry-chablis --version`
Expected: no compile errors; prints the current `Chablis <version>` line (version unchanged by this plan).

- [ ] **Step 6: Run the full suite (no GUI regressions in shared code)**
Run: `make test 2>&1 | tail -3`
Expected: PASS — checks count unchanged from Task 1.

- [ ] **Step 7: Commit**
```bash
git add gui/app.cpp src/build_slots.h src/build_slots.cpp
git -c user.name=CatDesuFR -c user.email=264607571+CatDesuFR@users.noreply.github.com commit -m "Chablis: Saves tab replacing the Builds card"
```

---

## Final verification

- `make test` green; `make` builds the program clean; `--version` smoke passes.
- Manual review (no GUI automation in this repo): the Saves tab appears in the sidebar; the Launcher no longer shows the builds card; Save current / Use / Rename / Delete wire to the storage layer; Use loads config into the active settings and opens Review launch.
