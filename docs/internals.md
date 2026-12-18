# Spotify internals spotifyao uses

Found on Spotify 1.2.95.453 (Linux Flatpak, Chromium 146), 2026-12-18. Everything
is looked up by name at run time, never by module id; each piece is optional.

## Getting in

- The page is `https://xpui.app.spotify.com/index.html`, bundled with **rspack**:
  globals `__webpack_modules__` (≈2800 modules) and `rspackChunkclient_web`.
- **Platform:** the React tree under `#main` (`__reactContainer$…`) has a context
  provider whose `memoizedProps.value` has `getRegistry`, `getSettingsAPI`,
  `getHistory`, … Walk fibers (child/sibling) until one matches.
- **Registry:** `platform.getRegistry()._map` is a `Map` keyed by Symbols whose
  `description` is the API name; `registry.resolve(symbol)` returns the API.
  Used: `PlaylistAPI`, `PlayerAPI`, `LocalFilesAPI`.

## PlaylistAPI

- `getContents(uri, {offset, limit, filter, sort, …})` → `{items, offset, limit, totalLength}`.
  The playlist view calls it in pages of 50. Items:
  `{uid, uri, name, album, artists, duration:{milliseconds}, addedAt, addedBy, isLocal, …}`.
  **Wrapping this method changes what the view shows**: an item spliced in is
  drawn by Spotify as a normal row (verified with a local track at row 3).
- `add(playlistUri, uris, location?, silent?, sourceContext?)`,
  `remove(playlistUri, [{uri, uid}])`, `move(playlistUri, [{uid}], location)`.
- Refresh after spotifyao changes: `getHistory().replace({pathname, search, state:{…new}})`
  makes the view refetch (keeps scroll). `emitUpdate()` is a no-op and the
  `_events.emit*Complete` events don't refetch.

## PlayerAPI

- `play(context, origin, options)`. For a playlist URI without `context.url`
  it goes to the playlist play service (server-side list, ignores pages).
  With `context.url` set it goes to the generic context player, which uses
  `context.pages: [{items:[{uri, uid, type}]}]` when given (how Spotify plays
  recommendation lists). spotifyao wraps `play` for playlists with local songs
  and passes the merged list as pages. **Not yet verified audibly.**
- `getState()` → `{context:{uri}, item:{uri, uid, name, …}, isPaused, positionAsOfTimestamp, duration, …}`.

## LocalFilesAPI

- `getIsEnabled()` / `setIsEnabled(bool)`; `getSources()` →
  `{defaultSources, folders:[{path}]}`; `addFolder({path})`; `getTracks()`.
- Local URIs come from tags: `spotify:local:<artist>:<album>:<title>:<seconds>`
  (`+` for spaces, percent-encoded). Tracks carry no file path, so an imported
  file is found by title/artist/length (`SAO.matchLocalTrack`).
- Flatpak Spotify has `xdg-music:ro`, so `~/Music/spotifyao` is readable at the
  same path inside the sandbox.

## UI

- Track rows: `[data-testid="tracklist-row"]`; a parent fiber's props have
  `item` (the full track, with `uid`), `index`, `contextUri`.
- Right-click menu: `div#context-menu` → `ul` → `li[role=presentation] > button[role=menuitem]`
  (icon `svg`, label `span`). Opened by the row's `contextmenu` event.
- Playlist header: **Add** is `button[data-restore-focus-key="assisted_curation"]`
  (only on playlists you can edit), **Mix** is `button[aria-label="Mix"]`; each
  sits in its own wrapper `div`.
- Explicit badge: `span[aria-label="Explicit"]` with an inner `span` "E".
