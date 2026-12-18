// Checking a pasted SoundCloud link before handing it to the helper.
const SAO = (globalThis.__spotifyaoLib ??= {});

SAO.parseSoundCloudUrl = text => {
    let u;
    try {
        const s = String(text ?? '').trim();
        u = new URL(/^https?:\/\//i.test(s) ? s : 'https://' + s);
    } catch {
        return { error: 'invalid' };
    }
    const host = u.hostname.toLowerCase();
    const parts = u.pathname.split('/').filter(Boolean);
    if (host === 'on.soundcloud.com') return parts.length === 1 ? { url: 'https://on.soundcloud.com/' + parts[0] } : { error: 'invalid' };
    if (host !== 'soundcloud.com' && host !== 'www.soundcloud.com' && host !== 'm.soundcloud.com') return { error: 'invalid' };
    if (parts[1] === 'sets') return { error: 'set' };
    const notTracks = ['likes', 'tracks', 'albums', 'sets', 'reposts', 'followers', 'following', 'popular-tracks', 'comments'];
    if (parts.length !== 2 || notTracks.includes(parts[1]) || ['discover', 'search', 'you', 'stream', 'charts'].includes(parts[0]))
        return { error: 'notTrack' };
    return { url: `https://soundcloud.com/${parts[0]}/${parts[1]}` };
};
