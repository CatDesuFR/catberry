# Chablis for Linux Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `catberry chablis run` opens a white-wine themed window that launches Roblox through Sober with the user's flags, frame cap, sky and packs.

**Architecture:** A C++17 core library with no window code, a command line on top, and a Dear ImGui window on top of that. Sober is driven only through its config file, its asset overlay and its Flatpak command. Windows gets its own plan once this works.

**Tech Stack:** C++17, make, Dear ImGui + GLFW (from `gui/`), nlohmann/json, stb_image, rg_etc1, curl.

**Spec:** [2026-12-24-chablis-design.md](../specs/2026-12-24-chablis-design.md)

## Global Constraints

- Never read or write the memory of Roblox or Sober, intercept traffic, or try to get flags past Roblox's allowlist.
- Back up a file before Chablis first changes it. Write to a temporary file, then rename.
- Never change Sober's files while Sober runs.
- Strings, packs and themes are untrusted: size limits, range checks, HTTPS only.
- Ship only files listed in `assets/CREDITS.md` with a licence that allows it.
- Branch `chablis` (orphan), worktree `~/projects/cpp/catberry-chablis`, program `catberry-chablis`, first version 0.1.0.
- Commit as CatDesuFR with no other attribution. Ask before pushing or publishing.
- Tests use a temporary home folder, never the real Sober folder.

## Review Focus

1. Sober's config has comments or unknown keys: both survive a change (Task 2).
2. Roblox updates and the sky format changes: the custom sky is removed and the user told (Task 4).
3. A hostile `chablis:` string or pack: nothing is applied and no path escapes its folder (Tasks 3, 5).
4. Sober is missing, or already running: a clear message and no change (Task 6).
5. No internet: Community says so; everything else works (Task 5).

---

### Task 1: Prove the two unknowns

Needs the user's OK first: it opens Sober on their account.

- [ ] Back up `asset_overlay` and `GlobalBasicSettings_13.xml`.
- [ ] Put a bright test sky (six KTX/ETC1 faces, mipmapped, 1024x1024) in `asset_overlay/android/textures/sky/`. The user joins a game with the default sky and says whether it shows. Then repeat in RIVALS.
- [ ] Set `FramerateCap` to 360, start Sober, and read the value again after it closes. The user reads the FPS counter in a game.
- [ ] Restore both backups. Write the results under "Facts" in the spec.

If the sky does not show, stop and revise the spec before Task 4. If 360 is not honoured, `kMaxFps` is 240.

### Task 2: Project, paths and Sober config

**Files:** `Makefile`, `src/paths.{h,cpp}`, `src/sober.{h,cpp}`, `tests/test_sober.cpp`

**Produces:**
- `struct Paths { fs::path soberConfig, overlay, apk, basicSettings, data; }; Paths findPaths(const fs::path &home);`
- `bool setFlags(const Paths &, const std::map<std::string, std::string> &, std::string &error);`
- `bool setFpsCap(const Paths &, int fps, std::string &error);`

- [ ] Failing tests: other keys and comments kept; broken JSON gives an error and leaves the file byte-identical; the first change makes one backup and later ones do not replace it; the cap changes only `FramerateCap`; 0 and `kMaxFps + 1` are refused.
- [ ] Implement, run `make test`, commit.

### Task 3: Settings, flags and strings

**Files:** `src/settings.{h,cpp}`, `src/flags.{h,cpp}`, `src/share.{h,cpp}`, `data/flags.json`, tests

**Produces:**
- `struct Settings { int fps; std::map<std::string, std::string> flags; std::string sky, theme; std::vector<std::string> packs; };`
- `enum class FlagState { Works, Ignored, Blocked }; FlagState flagState(const std::string &name);`
- `std::string exportString(const Settings &);`
- `struct Change { std::string key, before, after; bool ticked = true; };`
- `bool readString(const std::string &, const Settings &now, std::vector<Change> &, std::string &error);`
- `Settings applyTicked(Settings, const std::vector<Change> &);`

`data/flags.json` holds the 18 allowlisted flags with ranges from Sober's docs, the suggested presets, and the blocked list with a reason for each.

- [ ] Failing tests: export then import gives no changes; unticked changes are not applied; blocked flags are dropped and reported; unknown keys, a wrong version, bad base64 and strings over 64 KB are refused; exports contain no paths; `FFlagDebugSkyGray` with a custom sky gives a warning.
- [ ] Implement (`chablis:1:` + base64url JSON), run `make test`, commit.

### Task 4: Custom sky

**Files:** `src/ktx.{h,cpp}`, `src/sky.{h,cpp}`, `tests/test_sky.cpp`

**Produces:**
- `struct SkyFormat { int size, mips; uint32_t glFormat; }; bool readSkyFormat(const fs::path &apk, SkyFormat &);`
- `enum class SkyResult { Applied, UnknownFormat, BadImage, Failed }; SkyResult applySky(const Paths &, const fs::path &source, std::string &message);`
- `void removeSky(const Paths &);`

- [ ] Failing tests, using a small made-up APK: faces match its size, mip count and format; a panorama gives six faces with the right orientation; a changed APK triggers a rebuild; an unknown format removes the sky; `removeSky` leaves other overlay files alone.
- [ ] Implement, run `make test`, commit.

### Task 5: Community packs and starter set

**Files:** `src/packs.{h,cpp}`, `assets/`, `assets/CREDITS.md`, `tests/test_packs.cpp`

**Produces:**
- `struct Pack { std::string id, title, game, creator, source, config, license; std::vector<std::string> kinds; bool builtIn; };`
- `bool listPacks(std::vector<Pack> &, std::string &error);` (gallery, cached for a day)
- `bool readRules(const std::string &json, std::vector<Rule> &, std::string &error);`
- `bool exportForFleasion(const std::vector<Rule> &, const fs::path &out, std::string &error);`

- [ ] Failing tests: a gallery entry parses; packs with no licence are marked; `http://` and `file://` links are refused; files over 25 MB or that are not really images or audio are refused; an id containing `../` is refused; no internet returns the cached list and says so.
- [ ] Add Vineyard Sunset and make more original skies. Pick six Kenney CC0 sounds. Record all of them in `CREDITS.md`, with a test that every file in `assets/` is listed there.
- [ ] Implement, run `make test`, commit.

### Task 6: Launch and commands

**Files:** `src/launch.{h,cpp}`, `src/main.cpp`, `tests/test_launch.cpp`

**Produces:** `enum class LaunchResult { Started, NoSober, AlreadyRunning, Failed }; LaunchResult launch(const Paths &, const Settings &, std::string &message);` and every command in the spec.

- [ ] Failing tests with a fake `flatpak` on PATH: settings are written before the start; `NoSober` and `AlreadyRunning` change nothing; `import` without `--yes` lists the changes and applies none unless confirmed.
- [ ] Implement, run `make test`, commit.

### Task 7: The window

**Files:** `gui/app.cpp`, `gui/theme.{h,cpp}`, `gui/pages/*.cpp`, `themes/white-wine.css`, `tests/test_theme.cpp`; copy the platform and audio files from catberry's `gui/`.

**Produces:** `bool loadTheme(const std::string &css, Theme &, std::string &error);`

- [ ] Failing tests: the listed CSS variables load; unknown ones are ignored; a broken file keeps the current theme.
- [ ] Build Home, then the pages in the spec's order, to match the approved drawing. Every flag shows its state; the account notice is always visible on Engine; Community entries show creator and licence and say "Needs Fleasion" where true.
- [ ] Take screenshots of each page with `CHABLIS_SHOT`, show the user, commit.

### Task 8: Try it, then package

- [ ] Full run on the user's PC, with their OK: install, change a flag, sky and cap, launch, close, undo everything, and compare the restored files with the backups.
- [ ] README, changelog, Arch, Fedora, Debian and Ubuntu packages, following the `spotifyao` branch.
- [ ] Add `{"chablis", "catberry-chablis", "chablis"}` to `kTools` in `src/tools.cpp` on `main`, plus `ci/release-local.sh`.
- [ ] Final review of the whole branch. Ask before pushing and publishing.
