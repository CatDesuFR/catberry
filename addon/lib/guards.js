// Small rules that keep the add-on from losing data or breaking Spotify.
const SAO = (globalThis.__spotifyaoLib ??= {});

// Wraps an async fn so calls run one at a time, in call order.
SAO.queued = fn => {
    let last = Promise.resolve();
    return (...args) => {
        const run = last.then(() => fn(...args));
        last = run.catch(() => {});
        return run;
    };
};

// "Make local only" is the reverse of "Make public": only for a playlist's
// public local files, never for Spotify songs (that would take them out of a
// shared playlist).
SAO.canMakeLocalOnly = (t, editable) =>
    !!t && !t.saoLocalId && !!t.uid && !!t.isLocal && String(t.uri).startsWith('spotify:local:') && !!editable(t);

// Spotify's play() with spotifyao's hooks in front. A hook may return new
// arguments; if Spotify rejects those, the original request is played instead.
SAO.wrapPlay = (orig, hooks) => async function (context, origin, options = {}) {
    for (const hook of hooks) {
        let replaced;
        try {
            replaced = await hook(context, origin, options);
        } catch (e) {
            console.error('[spotifyao] play hook failed', e);
            continue;
        }
        if (!replaced) continue;
        try {
            return await orig.apply(this, replaced);
        } catch (e) {
            console.error('[spotifyao] Spotify refused the merged list; playing normally', e);
            break;
        }
    }
    return orig.call(this, context, origin, options);
};

// Ctrl+R (Cmd+R on a Mac), with or without Shift: reload Spotify's window.
SAO.isReloadKey = e =>
    !!e && !e.repeat && !e.altKey && !!(e.ctrlKey || e.metaKey) && String(e.key).toLowerCase() === 'r';
