// Local-only songs: kept on this PC, shown in place among a playlist's songs
// (marked LOCAL) and played in order. See lib/placement.js for where they sit.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    const I = () => SAO.internals;
    let state = {}; // playlistUri -> [{id, localUri, after, fallback, snapshot, addedAt}]
    const tracksByUri = new Map();
    const isLocalUid = uid => typeof uid === 'string' && uid.startsWith('sao:');

    const refreshTracks = async () => {
        try { for (const t of await I().localFiles.tracks()) tracksByUri.set(t.uri, t); } catch {}
    };
    const loaded = (async () => {
        await I().ready;
        state = (await SAO.call('getPlaylists')) || {};
        await refreshTracks();
    })();
    // One save at a time, so an older state never lands after a newer one.
    const save = SAO.queued(() => SAO.call('setPlaylists', state));
    const newId = () => Date.now().toString(36) + Math.random().toString(36).slice(2, 8);
    const snapshotOf = t => t && {
        type: 'track', uri: t.uri, name: t.name, album: t.album, artists: t.artists, duration: t.duration,
        isExplicit: !!t.isExplicit, isLocal: !!t.isLocal, discNumber: t.discNumber ?? 0, trackNumber: t.trackNumber ?? 0,
    };
    const localsOf = uri => state[uri] ?? [];
    const refreshIfShowing = uri => { if (I().nav.currentPlaylistUri() === uri) I().playlist.refresh(); };

    // Spotify's rows with ours spliced in, as full track items Spotify can draw.
    const withLocals = (items, locals) => {
        const byId = new Map(locals.map(l => [l.id, l]));
        const template = items.find(i => !isLocalUid(i.uid));
        return SAO.placeLocal(items, locals).map(r => {
            if (!r.local) return r;
            const l = byId.get(r.localId);
            const base = tracksByUri.get(l.localUri) ?? l.snapshot ??
                { type: 'track', uri: l.localUri, name: 'Missing file', artists: [], album: {}, duration: { milliseconds: 0 } };
            return { ...base, uid: r.uid, saoLocalId: l.id, isPlayable: true, playIndex: null, formatListAttributes: {},
                addedAt: l.addedAt ?? template?.addedAt, addedBy: template?.addedBy };
        });
    };
    // The playlist as shown here (Spotify's rows + local ones).
    const merged = uri => I().playlist.getContents(uri);

    const addLocalSongs = async (playlistUri, songs) => {
        await loaded;
        await refreshTracks();
        let rows = await merged(playlistUri);
        const list = (state[playlistUri] ??= []);
        for (const song of songs) {
            const id = newId();
            list.push({ id, localUri: song.localUri, ...SAO.anchorFor(rows, rows.length),
                snapshot: snapshotOf(tracksByUri.get(song.localUri)), addedAt: new Date().toISOString() });
            rows = [...rows, { uid: 'sao:' + id, uri: song.localUri }];
        }
        await save();
        refreshIfShowing(playlistUri);
    };

    const move = async (playlistUri, id, index) => {
        const rows = (await merged(playlistUri)).filter(r => r.uid !== 'sao:' + id);
        const entry = localsOf(playlistUri).find(l => l.id === id);
        if (!entry) return;
        Object.assign(entry, SAO.anchorFor(rows, index));
        await save();
        refreshIfShowing(playlistUri);
    };

    const remove = async (playlistUri, id) => {
        state[playlistUri] = localsOf(playlistUri).filter(l => l.id !== id);
        if (!state[playlistUri].length) delete state[playlistUri];
        await save();
        refreshIfShowing(playlistUri);
    };

    const makePublic = async (playlistUri, id) => {
        const rows = await merged(playlistUri);
        const entry = localsOf(playlistUri).find(l => l.id === id);
        if (!entry) return;
        const P = I().apis.PlaylistAPI;
        await P.add(playlistUri, [entry.localUri], SAO.realLocation(rows, { after: { uid: 'sao:' + id } }));
        await remove(playlistUri, id);
    };

    const makeLocal = async (playlistUri, uid) => {
        await loaded;
        const rows = await merged(playlistUri);
        const index = rows.findIndex(r => r.uid === uid);
        if (index < 0) return;
        const row = rows[index];
        const rest = rows.filter(r => r.uid !== uid);
        (state[playlistUri] ??= []).push({ id: newId(), localUri: row.uri, ...SAO.anchorFor(rest, index),
            snapshot: snapshotOf(row), addedAt: row.addedAt ?? new Date().toISOString() });
        await save();
        await I().apis.PlaylistAPI.remove(playlistUri, [{ uri: row.uri, uid }]);
        refreshIfShowing(playlistUri);
    };

    SAO.local = { addLocalSongs, move, remove, makePublic, makeLocal, loaded };

    (async () => {
        await loaded;
        const internals = I();
        if (!internals.has.contentsHook) return;

        // Show local songs inside Spotify's own list.
        internals.hookContents(uri => localsOf(uri).length > 0, (uri, items) => withLocals(items, localsOf(uri)));

        // Spotify's own "Remove from this playlist" and drag-to-reorder work on local rows too.
        const P = internals.apis.PlaylistAPI;
        const origRemove = P.remove, origMove = P.move;
        P.remove = async function (uri, rows) {
            const locals = rows.filter(r => isLocalUid(r.uid));
            if (locals.length) {
                const ids = new Set(locals.map(r => r.uid.slice(4)));
                state[uri] = localsOf(uri).filter(l => !ids.has(l.id));
                if (!state[uri].length) delete state[uri];
                await save();
            }
            const real = rows.filter(r => !isLocalUid(r.uid));
            if (real.length) await origRemove.call(this, uri, real);
            if (locals.length) refreshIfShowing(uri);
        };
        P.move = async function (uri, rows, location) {
            if (!localsOf(uri).length) return origMove.call(this, uri, rows, location);
            const all = await merged(uri);
            const moving = rows.map(r => r.uid);
            const locals = rows.filter(r => isLocalUid(r.uid));
            if (locals.length) {
                let anchor = SAO.anchorFromLocation(all, location, moving);
                for (const r of locals) {
                    const entry = localsOf(uri).find(l => 'sao:' + l.id === r.uid);
                    if (!entry) continue;
                    Object.assign(entry, anchor);
                    anchor = { after: r.uid, fallback: [anchor.after, ...anchor.fallback].filter(Boolean).slice(0, 10) };
                }
                await save();
            }
            const real = rows.filter(r => !isLocalUid(r.uid));
            if (real.length) await origMove.call(this, uri, real, SAO.realLocation(all, location));
            refreshIfShowing(uri);
        };

        // Playing a playlist that has local songs plays the list as shown here.
        if (internals.has.player) {
            internals.player.onPlay(async (context, origin, options) => {
                const uri = context?.uri;
                if (!uri?.startsWith('spotify:playlist:') || context.pages || !localsOf(uri).length) return null;
                const rows = await merged(uri);
                const sk = options?.skipTo;
                let start = 0;
                if (sk?.uid) start = Math.max(0, rows.findIndex(r => r.uid === sk.uid));
                else if (sk?.uri) start = Math.max(0, rows.findIndex(r => r.uri === sk.uri));
                else if (typeof sk?.index === 'number') start = sk.index;
                return [
                    { ...context, url: 'context://' + uri, pages: [{ items: rows.map(r => ({ uri: r.uri, uid: r.uid, type: 'track' })) }] },
                    origin,
                    { ...options, skipTo: { index: start, uid: rows[start]?.uid, uri: rows[start]?.uri } },
                ];
            });
        }

        // Right-click entries.
        const editable = t => !!t.playlistUri && internals.canEditCurrentPlaylist();
        internals.contextMenu.register({
            label: 'Move…',
            shouldShow: t => !!t.saoLocalId && !!t.playlistUri,
            onClick: async t => {
                const rows = (await merged(t.playlistUri)).filter(r => r.uid !== 'sao:' + t.saoLocalId);
                const select = SAO.ui.el('select', {},
                    SAO.ui.el('option', { value: '0' }, 'At the top'),
                    rows.map((r, i) => SAO.ui.el('option', { value: String(i + 1) }, `After ${i + 1}. ${r.name ?? r.uri}`)));
                const ok = await SAO.ui.dialog({
                    title: 'Move song',
                    body: SAO.ui.el('label', {}, 'Put it', select),
                    buttons: [{ label: 'Cancel', value: false }, { label: 'Move', value: true, primary: true }],
                });
                if (ok) await move(t.playlistUri, t.saoLocalId, Number(select.value));
            },
        });
        internals.contextMenu.register({
            label: 'Make public',
            shouldShow: t => !!t.saoLocalId && editable(t),
            onClick: async t => {
                await makePublic(t.playlistUri, t.saoLocalId);
                SAO.ui.toast('Added to the playlist for everyone.');
            },
        });
        internals.contextMenu.register({
            label: 'Make local only',
            shouldShow: t => SAO.canMakeLocalOnly(t, editable),
            onClick: async t => {
                await makeLocal(t.playlistUri, t.uid);
                SAO.ui.toast('Now only on this PC.');
            },
        });

        // The LOCAL tag on local rows (rows are recycled while scrolling, so keep it in sync).
        const tagRows = () => {
            for (const row of document.querySelectorAll('[data-testid="tracklist-row"]')) {
                const t = internals.trackFromRow(row);
                const tag = row.querySelector('.sao-local-tag');
                if (!t?.saoLocalId) { tag?.remove(); continue; }
                if (tag) continue;
                const title = [...row.querySelectorAll('div, span, a')].reverse().find(e => e.children.length === 0 && e.textContent.trim() === t.name);
                const line = title?.parentElement?.nextElementSibling ?? title?.parentElement;
                if (!line) continue;
                const badge = SAO.ui.el('span', { class: 'sao-local-tag', title: 'Only on this PC' }, 'LOCAL');
                line.prepend(badge);
            }
        };
        let pending = false;
        new MutationObserver(() => {
            if (pending) return;
            pending = true;
            requestAnimationFrame(() => { pending = false; tagRows(); });
        }).observe(document.body, { childList: true, subtree: true });

        // spotifyao's music folder is a local-files source, and local files are on.
        try {
            const { music } = await SAO.call('getPaths');
            if (internals.has.localFiles) await internals.localFiles.ensureSource(music);
        } catch (e) { console.warn('[spotifyao] local files source', e); }

        const current = internals.nav.currentPlaylistUri();
        if (current && localsOf(current).length) internals.playlist.refresh();
    })().catch(e => console.error('[spotifyao] local songs', e));
}
