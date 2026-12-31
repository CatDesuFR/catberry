# Chablis — Games & Users panel (design)

**Date:** 2026-12-31
**Status:** DESIGN — awaiting approval. No code yet. `chablis-v0.2.0` is the last
release.

## Intent / why

A Chablis-side panel to look up Roblox games and users by their real IDs, copy
those IDs, and — using the signed-in Roblox session Sober already holds — see
which friends are playing what, join them, and like/dislike games. Chablis
becomes a nicer front door to Roblox; the Roblox client itself is never modified.

## Goals

- Paste a **game id (placeId)** or **user id** in the search bar → resolve and
  show that one result.
- Right-click / 3-dots on a game or user → **Copy game id** / **Copy user id**.
- Game result: name, creator, live playing count, up/down votes; **Like /
  Dislike**; **Launch** through Sober; **friends playing this** list.
- A **friends activity** view: your friends, their presence (what they're
  playing), and **join a friend** by clicking them.
- Work degraded but useful when logged-out (see Non-goals / fallback).

## Non-goals / anti-goals

- No free-text game-name search (confirmed with user; lookup is by pasted id).
- No injecting UI into the Roblox client; no patching the client.
- No cache forging, no asset-ID swap, no CDN/checksum work (out of scope,
  permanently).
- The account cookie is never written into Chablis state, logs, URLs, or the
  Fleasion export, and never leaves the machine except to `*.roblox.com` over
  HTTPS.
- Not a mass/automated tool: calls are one-at-a-time, user-initiated.

## Constraints

- **Credential handling (firm):** read Sober's cookie file
  (`~/.var/app/org.vinegarhq.Sober/data/sober/cookies`, `0600`) at call time;
  extract only what's needed for the `Cookie:` header; never copy it into
  Chablis's own files, never log it, never place it in a query string.
- **Degrade gracefully:** if the cookie file is missing, unreadable, or the
  session is expired (401/403 from Roblox), drop to **logged-out mode** — id /
  username lookup, copy, and launch still work; friends / join / like are
  hidden with a short "sign in to Roblox in Sober" note.
- **Fragility:** the cookie path/format is Sober's internal detail; isolate all
  of it behind one small function so a Sober change is a one-spot fix.
- **Ban risk:** account-cookie API use is unsanctioned automation; keep calls
  minimal and user-triggered. Documented for the user; their account, their call.

## Approaches considered

1. **Reuse Sober's existing session (CHOSEN).** Read the cookie Sober already
   stores; no second sign-in; unlocks friends/join/likes. Cost: handling a
   full-account secret, and dependence on Sober's storage.
2. **Separate in-Chablis sign-in.** Rejected: redundant — the session already
   exists in Sober; a second login is worse UX and stores another credential.
3. **Logged-out only.** Rejected: drops friends, join, and like/dislike — three
   of the user's explicit asks. (Kept only as the automatic fallback.)

## The design (what the user meets)

A new top-level page (working name **"Games"**; in the sidebar near Launcher).

**Search bar (top):** one input. Accepts a numeric id. A heuristic decides
game vs user, or a small Game/User toggle sets it. Enter → resolve → show a
result card. (A pasted username is also accepted for users, via the
username→id endpoint, since it's public and cheap.)

**Game result card:** thumbnail (optional, later), name, creator, playing count,
👍/👎 counts. Buttons: **Launch**, **Like**, **Dislike** (Like/Dislike only when
logged in). Right-click / a 3-dots button → **Copy game id**. A **"Friends
playing"** section lists friends currently in that experience (logged in only);
clicking one joins them.

**User result card:** avatar (optional, later), username + display name.
Right-click / 3-dots → **Copy user id**. If logged in and it's a friend, show
their presence and a **Join** button.

**Friends activity view** (logged in): your friends with presence — Online /
In-Studio / **In-Game (game name)**. Click a friend in-game → **join** their
game. Right-click a friend → Copy user id; right-click the game they're in →
Copy game id.

**Logged-out mode:** search + copy + launch remain; the friends view and the
Like/Dislike/Join controls are replaced by a one-line hint.

## API surface (public Roblox endpoints)

- placeId → universeId: `GET apis.roblox.com/universes/v1/places/{placeId}/universe`
- game details: `GET games.roblox.com/v1/games?universeIds={id}`
- votes (read): `GET games.roblox.com/v1/games/votes?universeIds={id}`
- vote (write): `PATCH games.roblox.com/v1/games/{universeId}/user-votes`
  `{ "vote": true|false }` — **needs auth + `x-csrf-token`**
- user by id: `GET users.roblox.com/v1/users/{userId}`
- username → id: `POST users.roblox.com/v1/usernames/users`
- your id: `GET users.roblox.com/v1/users/authenticated` (auth)
- friends: `GET friends.roblox.com/v1/users/{userId}/friends` (auth)
- presence: `POST presence.roblox.com/v1/presence/users` `{ "userIds": [...] }`
  (auth; returns placeId/universeId/gameId for in-game friends)

## Networking changes

`src/fetch.h`/`fetch.cpp` currently does `fetchUrl(url, file, status)` (curl GET
to a file). Add a small authed variant: optional request headers
(`Cookie:`, `Content-Type`), POST/PATCH with a body, and capture of the
response's `x-csrf-token` header for the vote handshake (send once without the
token, read the token from the 403, retry with it). All Roblox calls go through
one new module (e.g. `src/roblox_api.{cpp,h}`) that also owns cookie reading and
the logged-in/logged-out decision.

## Implementation risks (to settle in the plan)

- **Join-a-friend mechanism.** Joining a friend's *specific server* uses Roblox's
  follow/join deep link; what Sober's launch path accepts (placeId only, vs.
  placeId + jobId/followUserId) must be verified. Fallback if the exact server
  can't be targeted: launch the *game* the friend is in. **Marked to-verify.**
- **CSRF + POST** is new plumbing for `fetch`; the vote handshake is the test
  case.
- **File collision with Codex's pending skins WIP.** That WIP already modifies
  `gui/app.cpp`, `Makefile`, `tests/main.cpp`, `tests/tests.h` — the same files
  this panel touches. This panel must be built **after** Codex's WIP is committed
  (or in isolation and merged carefully); building now would entangle the two in
  the same uncommitted files and make a clean commit impossible.

## Left to the builder

- Exact sidebar placement/label and the search game/user heuristic vs. toggle.
- Thumbnail/avatar images (optional first-pass; can ship text-only).
- Rate-limit/backoff behavior on the Roblox endpoints.

## Calls I made (for your review)

- Page name "Games" and a single smart search bar (not separate tabs) — changeable.
- Username lookup included for users (public, cheap) even though you said "by id".
- "Join" falls back to launching the game if the exact server can't be targeted.
