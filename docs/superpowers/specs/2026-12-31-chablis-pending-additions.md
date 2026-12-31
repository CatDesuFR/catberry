# Chablis — pending additions

**Date:** 2026-12-31
**Status:** PENDING — design/scoping notes only. Nothing here is built, approved
for build, or shipped. `chablis-v0.2.0` is the last release and contains none of
the below.

This note is a durable checkpoint so two in-flight threads are not lost while
Codex is paused on its usage limit.

---

## 1. Codex's skins / preview / sky-library work (uncommitted WIP)

Codex was working in the `chablis` worktree and paused mid-task. Its changes are
left **uncommitted in the working tree** on purpose, so it can resume in place —
they are deliberately NOT folded into the branch (standing rule: don't commit
another agent's uncommitted work).

**New files (untracked):**
- `gui/skins_panel.{cpp,h}` — a Skins panel: import up to 12 skin textures and
  preview them on a weapon mesh (orbit + flat view, pick, copy).
- `src/skin_preview.{cpp,h}` — OBJ mesh parser + software rasterizer that renders
  a skin image on a mesh (`arcCaster()` built-in mesh, `sampleSkin()`), centered
  and fitted to a unit sphere, with a raster workload cap.
- `src/sky_library.{cpp,h}` — register local sky *folders* as `folder:` sky
  choices in Chablis's shared data (read/register/unregister, batch validation).
- `tests/test_skin_preview.cpp`.

**Modified (tracked):** `Makefile`, `README.md`, `gui/app.cpp`,
`tests/main.cpp`, `tests/test_sky.cpp`, `tests/tests.h`.

**Boundary check:** legit. Local texture import + local mesh preview + local sky
folders. No content-cache forging, no asset-ID swap, no CDN/checksum work.

**Before it can ship:** Codex finishes wiring, then build clean + suite green +
review, then a normal commit (by Codex or, once complete, as reviewed work).

---

## 2. Games & Users by ID, + friends activity (requested feature)

A **Chablis-side panel** using Roblox's **public API** — not a menu injected into
the Roblox client (that would need client patching, which is off the table).

**Confirmed scope (from the user):**
1. "Game id" = **placeId** (the number in `roblox.com/games/<id>`, the one
   Chablis launches). Users = **userId**.
2. **Lookup is by pasting an ID** into the search bar (an ID copied via
   right-click / 3-dots → "Copy game id" / "Copy user id"). No free-text
   name search is required.
3. For games: **like / dislike**, **see friends playing** a game, and
   **join a friend** by clicking them.

**Interactions:** right-click / 3-dots on a game or user → "Copy …id"
(`ImGui::SetClipboardText`). Paste an id in the search bar to resolve it.

**Buildable logged-out (reliable public endpoints):**
- placeId → universeId → experience details (name, creator, playing count).
- userId or username → user (name, display name).
- Copy ids; launch a resolved placeId through Sober's existing launch path.

**Requires the user's Roblox login (`.ROBLOSECURITY` session):**
- Friends list + presence → "friends playing this game".
- Joining a friend's specific server.
- Like / dislike votes (authenticated POST + CSRF token).

**OPEN DECISION (blocks the design):** does Chablis obtain the user's Roblox
session — read Sober's stored cookie, or add a sign-in — or stay logged-out
(id/username lookup + copy + launch only)? All of item 3 and the vote buttons
depend on this.

**Boundary check:** not circumvention — every call above is the user's *own*
account against public/official endpoints. No cache forging or asset-ID swap.

---

Neither thread is built. `0.2.0` is unchanged.
