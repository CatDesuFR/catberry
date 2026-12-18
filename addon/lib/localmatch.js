// Finding the local-file track Spotify made for a file we just put in the music folder.
// Spotify names a track from its tags, or from the file name when it has none.
const SAO = (globalThis.__spotifyaoLib ??= {});

SAO.matchLocalTrack = (tracks, { title, artist, durationMs, fileName }) => {
    const want = (title || (fileName || '').replace(/\.[^.]+$/, '')).trim().toLowerCase();
    const wantArtist = (artist || '').trim().toLowerCase();
    for (const t of tracks) {
        if ((t.name || '').trim().toLowerCase() !== want) continue;
        const artists = (t.artists || []).map(a => (a.name || '').trim().toLowerCase()).filter(Boolean);
        if (wantArtist && artists.length && !artists.includes(wantArtist)) continue;
        if (Math.abs((t.duration?.milliseconds ?? 0) - durationMs) > 1500) continue;
        return t.uri;
    }
    return null;
};
