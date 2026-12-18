// Spotify's own APIs and UI hooks, found at run time (see docs/internals.md).
// Every piece is optional: SAO.internals.has says which were found.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    const has = { playlist: false, player: false, localFiles: false, contextMenu: false, contentsHook: false };
    const sleep = ms => new Promise(r => setTimeout(r, ms));
    let platform = null;
    const apis = {};

    const findPlatform = () => {
        const root = document.querySelector('#main');
        if (!root) return null;
        const key = Object.keys(root).find(k => k.startsWith('__reactContainer$'));
        if (!key) return null;
        const stack = [root[key]];
        for (let n = 0; stack.length && n < 300000; n++) {
            const f = stack.pop();
            if (!f) continue;
            const v = f.memoizedProps?.value;
            if (v && typeof v.getRegistry === 'function' && typeof v.getHistory === 'function') return v;
            if (f.sibling) stack.push(f.sibling);
            if (f.child) stack.push(f.child);
        }
        return null;
    };

    const resolveApis = () => {
        const reg = platform.getRegistry();
        for (const [sym] of reg._map ?? []) {
            const name = String(sym?.description ?? sym);
            if (['PlaylistAPI', 'PlayerAPI', 'LocalFilesAPI'].includes(name)) {
                try { apis[name] = reg.resolve(sym); } catch (e) { console.warn('[spotifyao] no', name, e); }
            }
        }
        has.playlist = typeof apis.PlaylistAPI?.getContents === 'function' && typeof apis.PlaylistAPI?.add === 'function';
        has.contentsHook = has.playlist;
        has.player = typeof apis.PlayerAPI?.play === 'function';
        has.localFiles = typeof apis.LocalFilesAPI?.getTracks === 'function';
        has.contextMenu = true;
    };

    const ready = (async () => {
        for (let i = 0; i < 240 && !platform; i++) {
            platform = findPlatform();
            if (!platform) await sleep(500);
        }
        if (!platform) throw new Error("couldn't find Spotify's platform");
        resolveApis();
    })();
    ready.catch(e => console.error('[spotifyao]', e));

    // ---- playlist contents hook: fn(playlistUri, items) -> new items, or null to leave them.
    const contentHooks = [];
    let contentsWrapped = false;
    const wrapContents = () => {
        if (contentsWrapped || !has.contentsHook) return;
        contentsWrapped = true;
        const P = apis.PlaylistAPI;
        const orig = P.getContents;
        P.getContents = async function (uri, opts) {
            const first = await orig.call(this, uri, opts);
            // Searching or sorting inside a playlist shows Spotify's own list.
            if (!contentHooks.length || opts?.filter || (opts?.sort && Object.keys(opts.sort).length)) return first;
            try {
                let all = null;
                for (const hook of contentHooks) {
                    if (!hook.wants(uri)) continue;
                    if (!all) {
                        all = first.totalLength <= (first.items?.length ?? 0) && !opts?.offset
                            ? first.items
                            : (await orig.call(this, uri, { ...opts, offset: 0, limit: Math.max(first.totalLength, 1) })).items;
                    }
                    all = hook.fn(uri, all) ?? all;
                }
                if (!all) return first;
                const offset = opts?.offset ?? 0, limit = opts?.limit ?? all.length;
                return { ...first, items: all.slice(offset, offset + limit), offset, limit, totalLength: all.length };
            } catch (e) {
                console.error('[spotifyao] contents hook failed', e);
                return first;
            }
        };
    };

    // ---- play hook: fn(context, origin, options) -> [context, origin, options] to play instead, or null.
    const playHooks = [];
    let playWrapped = false;
    const wrapPlay = () => {
        if (playWrapped || !has.player) return;
        playWrapped = true;
        const Pl = apis.PlayerAPI;
        const orig = Pl.play;
        Pl.play = async function (context, origin, options = {}) {
            for (const fn of playHooks) {
                try {
                    const replaced = await fn(context, origin, options);
                    if (replaced) return orig.apply(this, replaced);
                } catch (e) {
                    console.error('[spotifyao] play hook failed', e);
                }
            }
            return orig.call(this, context, origin, options);
        };
    };

    // ---- right-click menu entries on track rows.
    const menuEntries = [];
    let lastTrack = null;
    const trackFromRow = row => {
        const fk = Object.keys(row).find(k => k.startsWith('__reactFiber$'));
        let item = null, index = null, contextUri = null;
        for (let f = fk && row[fk], d = 0; f && d < 30; f = f.return, d++) {
            const p = f.memoizedProps || {};
            if (contextUri == null && typeof p.contextUri === 'string') contextUri = p.contextUri;
            if (index == null && typeof p.index === 'number') index = p.index;
            if (!item && p.item && typeof p.item === 'object' && p.item.uri) item = p.item;
            if (item && contextUri) break;
        }
        if (!item) return null;
        return {
            uri: item.uri, uid: item.uid ?? null, name: item.name, artists: item.artists ?? [],
            durationMs: item.duration?.milliseconds ?? 0, isLocal: !!item.isLocal, saoLocalId: item.saoLocalId ?? null,
            index, playlistUri: contextUri?.startsWith('spotify:playlist:') ? contextUri : null,
        };
    };
    const addMenuEntries = menu => {
        if (!lastTrack || menu.querySelector('.sao-menu-item')) return;
        const list = menu.querySelector('ul');
        const template = [...menu.querySelectorAll('li[role="presentation"]')]
            .find(li => li.querySelector('button[role="menuitem"]') && !li.querySelector('button[aria-expanded="true"], [aria-haspopup]'));
        if (!list || !template) return;
        const track = lastTrack;
        for (const entry of menuEntries) {
            let show = false;
            try { show = entry.shouldShow(track); } catch {}
            if (!show) continue;
            const li = template.cloneNode(true);
            li.classList.add('sao-menu-item');
            const button = li.querySelector('button');
            button.removeAttribute('aria-expanded');
            li.querySelector('svg')?.remove();
            const label = li.querySelector('span');
            if (label) label.textContent = entry.label;
            for (const extra of [...button.children].slice(1)) extra.remove();
            button.addEventListener('click', e => {
                e.preventDefault();
                e.stopPropagation();
                document.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape', bubbles: true }));
                document.body.dispatchEvent(new MouseEvent('mousedown', { bubbles: true }));
                Promise.resolve().then(() => entry.onClick(track)).catch(err => SAO.ui?.toast?.(err.message));
            });
            list.appendChild(li);
        }
    };
    document.addEventListener('contextmenu', e => {
        const row = e.target?.closest?.('[data-testid="tracklist-row"]');
        lastTrack = row ? trackFromRow(row) : null;
    }, true);
    // The add-on can run before the page has a document element.
    const whenDom = fn => document.documentElement ? fn()
        : new MutationObserver((_, o) => { if (document.documentElement) { o.disconnect(); fn(); } }).observe(document, { childList: true });
    whenDom(() => new MutationObserver(() => {
        const menu = document.querySelector('#context-menu');
        if (menu && menuEntries.length) addMenuEntries(menu);
    }).observe(document.documentElement, { childList: true, subtree: true }));

    SAO.internals = {
        ready,
        has,
        get apis() { return apis; },
        playlist: {
            getContents: async uri => (await apis.PlaylistAPI.getContents(uri, { offset: 0, limit: 10000 })).items,
            add: (uri, trackUris) => apis.PlaylistAPI.add(uri, trackUris, { after: 'end' }),
            remove: (uri, rows) => apis.PlaylistAPI.remove(uri, rows),
            refresh: () => {
                const H = platform.getHistory();
                const loc = H.location;
                H.replace({ pathname: loc.pathname, search: loc.search, state: { ...(loc.state || {}), sao: Date.now() } });
            },
        },
        player: {
            // Plays `items` ([{uri, uid}]) as the playlist's context, starting at startIndex.
            playItems: (contextUri, items, startIndex = 0, origin = { featureIdentifier: 'playlist' }) =>
                apis.PlayerAPI.play(
                    { uri: contextUri, url: 'context://' + contextUri, pages: [{ items: items.map(i => ({ uri: i.uri, uid: i.uid, type: 'track' })) }] },
                    origin,
                    { skipTo: { index: startIndex, uid: items[startIndex]?.uid, uri: items[startIndex]?.uri } },
                ),
            getState: () => apis.PlayerAPI.getState(),
            events: () => apis.PlayerAPI.getEvents(),
            onPlay(fn) { playHooks.push(fn); wrapPlay(); },
        },
        localFiles: {
            ensureSource: async path => {
                const L = apis.LocalFilesAPI;
                if (!(await L.getIsEnabled())) await L.setIsEnabled(true);
                const { folders = [] } = await L.getSources();
                if (!folders.some(f => f.path === path)) await L.addFolder({ path });
            },
            // Spotify doesn't watch its folders for new files; re-adding the folder
            // makes it rescan at once, so do that if the file isn't listed quickly.
            localUriFor: async (meta, timeoutMs = 30000, rescanFolder = null) => {
                const L = apis.LocalFilesAPI;
                const end = Date.now() + timeoutMs;
                let rescanned = !rescanFolder;
                for (const start = Date.now(); Date.now() < end;) {
                    const uri = SAO.matchLocalTrack(await L.getTracks(), meta);
                    if (uri) return uri;
                    if (!rescanned && Date.now() - start > 2000) {
                        rescanned = true;
                        try {
                            await L.removeFolder({ path: rescanFolder });
                            await L.addFolder({ path: rescanFolder });
                        } catch (e) { console.warn('[spotifyao] rescan', e); }
                    }
                    await sleep(1000);
                }
                return null;
            },
            tracks: () => apis.LocalFilesAPI.getTracks(),
        },
        contextMenu: { register(entry) { menuEntries.push(entry); } },
        trackFromRow,
        canEditCurrentPlaylist: () => !!document.querySelector('button[data-restore-focus-key="assisted_curation"]'),
        hookContents(wants, fn) { contentHooks.push({ wants, fn }); wrapContents(); },
        nav: {
            currentPlaylistUri() {
                const m = /^\/playlist\/([A-Za-z0-9]+)/.exec(platform?.getHistory().location.pathname ?? '');
                return m ? 'spotify:playlist:' + m[1] : null;
            },
            onChange(fn) { ready.then(() => platform.getHistory().listen(() => fn())); },
        },
    };
}
