# Chablis Games & Users panel — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans or superpowers:subagent-driven-development to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Chablis "Games" page that looks up Roblox games/users by id, copies their ids, launches games, and — using Sober's existing Roblox session — shows friends' presence, joins them, and likes/dislikes games, degrading to a logged-out lookup when no session is present.

**Architecture:** All Roblox network and credential access lives behind two new modules — `src/roblox_session` (reads Sober's cookie) and `src/roblox_api` (typed endpoint calls, JSON parsers, and orchestration through an injectable `Fetcher` seam so logic is unit-testable without the network). `src/fetch` gains an authed request (headers, POST/PATCH, response-header capture for CSRF). The GUI page in `gui/app.cpp` only calls `roblox_api` via the existing async `job()` pattern and never touches the cookie.

**Tech Stack:** C++17, Dear ImGui, nlohmann/json (already vendored), curl (via `fetch`), the existing `CHECK`/`make test` harness.

**Spec:** `docs/superpowers/specs/2026-12-31-chablis-games-users-panel-design.md`

## Global Constraints

- **Cookie is a full-account secret.** Read at call time from
  `~/.var/app/org.vinegarhq.Sober/data/sober/cookies`; send only as a `Cookie:`
  request header to `*.roblox.com` over HTTPS. Never place it in a URL/query
  string, never write it to Chablis state/logs/exports, never return it to the
  GUI layer.
- **Degrade to logged-out mode** (id/username lookup + copy + launch) whenever the
  cookie is missing, unreadable, or rejected (401/403): friends/join/like are
  hidden, never crash.
- **Isolation:** every Roblox network call and all cookie access go through
  `src/roblox_api` / `src/roblox_session`. `gui/app.cpp` never reads the cookie
  file or builds a Roblox URL itself.
- **No circumvention:** no content-cache forging, asset-ID swap, or CDN/checksum
  work. Only the user's own account against official public endpoints.
- **Commit identity:** `git -c user.name=CatDesuFR -c user.email=264607571+CatDesuFR@users.noreply.github.com`.
- **BUILD ORDER (blocking):** every task below registers a new `.o`/test in
  `Makefile`, `tests/main.cpp`, `tests/tests.h`, and Tasks 4–5 edit
  `gui/app.cpp` — the same files Codex's pending skins WIP has uncommitted. Do
  not begin Task 1 until Codex's WIP is committed (or the work is done in an
  isolated worktree off `origin/chablis` and merged with care). Starting sooner
  would entangle both changes in the same uncommitted files.

## Review Focus

- **Missing/expired/malformed cookie** → logged-out mode, no crash, no secret leak. Tested in Task 1 (`readSessionCookie` cases) and Task 3 (`lookupGame` with empty cookie still resolves public data).
- **Nonexistent placeId/userId / empty API array** → clean "not found", no crash, no bad deref. Tested in Task 3 (`parseGameInfo`/`parseUser` on empty `data`).
- **CSRF handshake** → first 403 carrying `x-csrf-token`, retry with it succeeds; token absent → one clear failure, never an infinite retry loop. Tested in Task 3 (`castVote` with a scripted stub Fetcher).
- **Rate-limit (HTTP 429)** → surfaced as a clear message, bounded (no hammering). Tested in Task 3 (`lookupGame` with a 429 stub → error, single attempt).
- **Secret never leaks** → the cookie value appears only in `Request.cookie`, never in `Request.url`, and is never passed to a file writer. Tested in Task 3 (recording stub asserts `url.find(cookie)==npos` across every call).

---

### Task 1: Roblox session cookie reader

**Files:**
- Create: `src/roblox_session.h`, `src/roblox_session.cpp`
- Create: `tests/test_roblox_session.cpp`
- Modify: `Makefile` (compile `roblox_session.o` + the test), `tests/main.cpp`, `tests/tests.h` (register the suite)

**Interfaces:**
- Produces:
  - `fs::path roblox::defaultSoberCookieFile(const char *home)` → `<home>/.var/app/org.vinegarhq.Sober/data/sober/cookies`
  - `std::string roblox::readSessionCookie(const fs::path &file)` → the file's trimmed contents **iff** they contain `.ROBLOSECURITY=`; otherwise `""`. Reads at most a small cap (e.g. 16 KiB). Never logs.
  - `bool roblox::loggedIn(const fs::path &file)` → `!readSessionCookie(file).empty()`

- [ ] **Step 1: Failing tests.** In `tests/test_roblox_session.cpp`:
  - `readSessionCookie` on a fixture file containing `.RBXIDCHECK=x; .ROBLOSECURITY=FAKE; GuestData=y` returns the full trimmed string and `loggedIn` is true.
  - On a fixture with no `.ROBLOSECURITY` → `""`, `loggedIn` false.
  - On a missing path → `""`, no throw.
  - `defaultSoberCookieFile("/home/u")` ends with `.var/app/org.vinegarhq.Sober/data/sober/cookies`.
- [ ] **Step 2: Run, verify failure** (`make test` → the new suite fails to link/assert).
- [ ] **Step 3: Implement** `src/roblox_session.{h,cpp}` to pass, using the existing file-read helper (`readFile`/`slurp`) with the size cap.
- [ ] **Step 4: Run, verify pass** (`make test`).
- [ ] **Step 5: Commit** (`roblox_session.*`, `tests/test_roblox_session.cpp`, `Makefile`, `tests/main.cpp`, `tests/tests.h`).

### Task 2: Authed HTTP request in `fetch`

**Files:**
- Modify: `src/fetch.h`, `src/fetch.cpp`
- Create: `tests/test_fetch_authed.cpp` (or extend an existing fetch test)
- Modify: `Makefile`, `tests/main.cpp`, `tests/tests.h`

**Interfaces:**
- Consumes: the existing curl invocation in `fetch.cpp`.
- Produces:
  - `struct roblox::HttpResult { int status=0; std::string body, csrfToken; };` (or place in `fetch.h` as `AuthedResult`)
  - `bool authedRequest(const std::string &method, const std::string &url, const std::string &cookie, const std::string &csrfToken, const std::string &body, HttpResult &out);` — curl with `-X method`, `-H "Cookie: …"` (only when non-empty), `-H "x-csrf-token: …"` (only when non-empty), `--data` body for POST/PATCH, headers dumped to a temp file via `-D`, body to a temp file via `-o`.
  - `std::string parseResponseHeader(const std::string &headerDump, const std::string &name)` — pure, case-insensitive; used to pull `x-csrf-token`.

- [ ] **Step 1: Failing tests.** `parseResponseHeader` extracts `x-csrf-token` from a multi-line header dump (case-insensitive, trims CRLF); returns `""` when absent. A `file://` GET through `authedRequest("GET", fileUrl, "", "", "", out)` yields `out.status` 0/200-equivalent and the file body (mirrors existing `fetchUrl` file:// tests).
- [ ] **Step 2: Run, verify failure.**
- [ ] **Step 3: Implement** in `fetch.cpp`. Keep the cookie out of logs; pass it only via `-H`. (Network POST/CSRF is exercised for real in Task 3's integration; here only the header parser and the file:// path are unit-tested.)
- [ ] **Step 4: Run, verify pass.**
- [ ] **Step 5: Commit.**

### Task 3: Roblox API — parsers, orchestration, CSRF, query heuristic

**Files:**
- Create: `src/roblox_api.h`, `src/roblox_api.cpp`
- Create: `tests/test_roblox_api.cpp`
- Modify: `Makefile`, `tests/main.cpp`, `tests/tests.h`

**Interfaces:**
- Consumes: Task 2's `authedRequest`/`HttpResult`; nlohmann/json.
- Produces (in `namespace roblox`):
  - `struct Request { std::string method, url, cookie, csrfToken, body; };`
  - `struct Response { int status=0; std::string body, csrfToken; };`
  - `using Fetcher = std::function<bool(const Request&, Response&)>;`
  - `Fetcher liveFetcher();` — wraps `authedRequest`, copying `cookie`→Cookie header (never into the URL).
  - Pure parsers: `bool parseUniverseId(const std::string&, std::string&)`, `bool parseGameInfo(const std::string &details, const std::string &votes, GameInfo&)`, `bool parseUser(const std::string&, UserInfo&)`, `bool parseUserByUsername(const std::string&, UserInfo&)`, `bool parsePresence(const std::string&, std::vector<FriendPresence>&)`, `bool parseFriends(const std::string&, std::vector<UserInfo>&)`.
  - Structs: `GameInfo{universeId,placeId,name,creator; long playing,up,down;}`, `UserInfo{userId,name,displayName;}`, `FriendPresence{userId,name; int presenceType; std::string placeId,universeId,lastLocation;}`.
  - Orchestration (take a `const Fetcher&`): `lookupGame`, `lookupUserById`, `lookupUserByName`, `castVote` (CSRF handshake inside), `myFriendsPresence`. Each returns `bool` + fills an `error` string; on 401/403 the error marks "needs login".
  - `enum class Query { GameId, UserId, Username, Invalid };` and `Query classifyQuery(const std::string &text, bool userMode)` — all-digits (≤20) is an id; else a username only in user mode; else Invalid.

- [ ] **Step 1: Failing tests** in `tests/test_roblox_api.cpp` (JSON fixtures, stub `Fetcher`):
  - Parsers: `parseGameInfo` on a real-shaped `{"data":[{...}]}` + votes `{"data":[{"upVotes":..,"downVotes":..}]}`; empty `data` → false. `parseUser`, `parseUserByUsername`, `parsePresence`, `parseFriends` likewise, incl. empty/missing fields → false, no throw.
  - `classifyQuery("123456", false)`→GameId; `("123", true)`→UserId; `("Builderman", true)`→Username; `("Builderman", false)`→Invalid.
  - `castVote` with a stub that returns 403+`csrfToken="T"` on the first call and 200 on the retry (asserting the retry carried `x-csrf-token="T"`) → true; stub that 403s with no token → false, exactly 1 retry max.
  - `lookupGame` with a 429 stub → false, error non-empty, **one** attempt.
  - **Secret test:** a recording stub captures every `Request`; after `lookupGame(fetcher, "SECRET", "606849621", …)`, assert no recorded `url` contains `"SECRET"` (cookie rode only in `Request.cookie`).
- [ ] **Step 2: Run, verify failure.**
- [ ] **Step 3: Implement** `roblox_api.{h,cpp}`. `liveFetcher` builds the `authedRequest` call; orchestration composes endpoint URLs (from the design's API surface), parses with the pure parsers, and does the CSRF retry in `castVote`.
- [ ] **Step 4: Run, verify pass.**
- [ ] **Step 5: Commit.**

### Task 4: GUI "Games" page — lookup, copy-id, launch, votes

**Files:**
- Modify: `gui/app.cpp` (new `Page::Games`, sidebar entry, `pageGames()`, async jobs)
- Modify: `Makefile` (link `roblox_api.o`, `roblox_session.o` into the program)

**Interfaces:**
- Consumes: Task 1 `loggedIn`/`defaultSoberCookieFile`, Task 3 `lookupGame`/`lookupUserById`/`lookupUserByName`/`castVote`/`classifyQuery`, `liveFetcher`; the existing `job()`/`take()`/`toast()`/`startLaunch` and `ImGui::SetClipboardText`.

- [ ] **Step 1:** Add `Games` to the `Page` enum + `kPages` + the sidebar group, and a `pageGames()` with: a search `InputText` + optional Game/User toggle; an async lookup job resolving via `classifyQuery` → the right `lookup*`; a result card showing the fields; a **right-click context menu / 3-dots** with "Copy game id"/"Copy user id" (`SetClipboardText` + toast); a **Launch** button (reusing the launch path for a resolved placeId); **Like/Dislike** buttons visible only when `loggedIn(defaultSoberCookieFile(getenv("HOME")))`, each firing a `castVote` job.
- [ ] **Step 2: Build** (`make`) — program compiles clean, no warnings.
- [ ] **Step 3: Manual smoke / code review** (GUI isn't unit-tested): resolve a known placeId, copy its id, launch; resolve a userId and a username; confirm Like/Dislike are hidden when logged-out. Record results in the ledger.
- [ ] **Step 4: Commit.**

### Task 5: Friends activity + join

**Files:**
- Modify: `gui/app.cpp` (friends view inside/after `pageGames()`)
- Modify: the launch path (wherever `startLaunch`/Sober invocation lives) to support joining a friend, if feasible.

**Interfaces:**
- Consumes: Task 3 `myFriendsPresence`; the launch path.

- [ ] **Step 1: Verify the join mechanism first** (spike, no commit): determine what Sober's launcher accepts — placeId only, or placeId + jobId/followUserId — for joining a friend's server. Record the finding in the ledger. If only placeId is accepted, "Join" launches the *game the friend is in* (documented fallback).
- [ ] **Step 2:** A friends view: `myFriendsPresence` job → list friends with presence (Online / In-Studio / In-Game `<game>`); clicking an in-game friend triggers the join (or fallback launch); right-click a friend → "Copy user id", right-click their game → "Copy game id". Whole view hidden in logged-out mode.
- [ ] **Step 3: Build** (`make`) clean.
- [ ] **Step 4: Manual smoke / code review** with a logged-in session: friends list populates, presence shows, join launches. Ledger the result (and whether exact-server join or game fallback was used).
- [ ] **Step 5: Commit.**

## Final verification

- `make test` green; `make` builds the program clean (no warnings).
- Re-read the Global Constraints: grep the tree to confirm the cookie is read only in `roblox_session`/`roblox_api` and never written to a Chablis state/log file.
- Whole-branch review (fresh reviewer, most capable model) against the Review Focus, then one TDD fix pass for Critical/Important.
