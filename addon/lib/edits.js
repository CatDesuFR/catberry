// Rules for local edits (title, artist, cover) that don't need the page.
const SAO = (globalThis.__spotifyaoLib ??= {});

SAO.durationOk = (videoMs, songMs) => videoMs <= songMs;

const mmss = ms => {
    const s = Math.round(ms / 1000);
    return `${Math.floor(s / 60)}:${String(s % 60).padStart(2, '0')}`;
};
SAO.tooLongMessage = (videoMs, songMs) =>
    `That video is ${mmss(videoMs)}, longer than the song (${mmss(songMs)}). Pick one that's the same length or shorter.`;

SAO.editedText = (original, edit, field) => edit?.[field] || original;

// Where a looping video cover should be, in seconds, at this point of the song.
SAO.videoTime = (songPositionMs, videoDurationMs) =>
    videoDurationMs > 0 ? (songPositionMs % videoDurationMs) / 1000 : 0;

SAO.imageId = url => {
    const m = /(?:spotify:image:|\/image\/)([0-9a-f]+)/i.exec(url || '');
    return m ? m[1] : null;
};
