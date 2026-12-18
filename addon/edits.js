// Local edits: a song's title, artist and cover changed in Spotify on this PC only.
// Applied by swapping text and covers where Spotify shows the song; Spotify's own
// nodes are only hidden or have their text changed, never removed.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    const I = () => SAO.internals;
    let edits = {};
    // Video codecs this Spotify can play (its Linux builds have no H.264); others are converted.
    const playableCodecs = (() => {
        const v = document.createElement('video');
        const types = { h264: 'video/mp4; codecs="avc1.42E01E"', hevc: 'video/mp4; codecs="hvc1.1.6.L93.B0"',
            vp9: 'video/mp4; codecs="vp09.00.10.08"', av1: 'video/mp4; codecs="av01.0.05M.08"', vp8: 'video/webm; codecs="vp8"' };
        return Object.keys(types).filter(k => v.canPlayType(types[k]));
    })();
    const coverUrl = cover => 'https://xpui.app.spotify.com/spotifyao/' + cover;
    const isVideo = cover => /\.mp4$/i.test(cover || '');

    // ---- text: change a text node's value, remembering the original.
    const originals = new WeakMap();
    const setText = (node, value) => {
        if (!originals.has(node) || (node.nodeValue !== value && node.nodeValue !== originals.get(node).ours))
            originals.set(node, { text: node.nodeValue, ours: value });
        originals.get(node).ours = value;
        if (node.nodeValue !== value) node.nodeValue = value;
    };
    const added = new WeakSet(); // text nodes we created where Spotify had none
    const restoreText = node => {
        if (added.has(node)) { node.remove(); originals.delete(node); return; }
        const o = originals.get(node);
        if (o && node.nodeValue === o.ours) node.nodeValue = o.text;
        originals.delete(node);
    };
    const textNodes = el => {
        const out = [];
        const w = document.createTreeWalker(el, NodeFilter.SHOW_TEXT);
        while (w.nextNode()) if (!w.currentNode.parentElement?.closest('.sao-local-tag')) out.push(w.currentNode);
        return out;
    };
    // Title: the text node reading the original name (or our edit of it).
    const titleNode = (container, name) => textNodes(container).find(n => {
        const o = originals.get(n);
        return n.nodeValue.trim() === name || (o && n.nodeValue === o.ours);
    });
    // Songs without an artist (untagged local files) have an empty line: add a text node.
    const applyArtist = (line, artist) => {
        let nodes = textNodes(line).filter(n => n.nodeValue.trim() || originals.has(n));
        if (!nodes.length) {
            let deepest = line;
            while (deepest.lastElementChild && !deepest.lastElementChild.matches('.sao-local-tag')) deepest = deepest.lastElementChild;
            const n = document.createTextNode('');
            added.add(n);
            deepest.append(n);
            nodes = [n];
        }
        nodes.forEach((n, i) => setText(n, i === 0 ? artist : ''));
    };
    // The artist line next to a row's title: the smallest element holding all of
    // the artist links; local songs have no links, so the title's next sibling.
    const artistLine = titleEl => {
        const box = titleEl?.parentElement;
        if (!box) return null;
        const links = [...box.querySelectorAll('a[href*="/artist/"]')];
        if (!links.length) {
            // The artist line is the last element after the title (badges come between).
            let last = null;
            for (let n = titleEl.nextElementSibling; n; n = n.nextElementSibling)
                if (!n.matches('.sao-local-tag, [aria-label="Explicit"]')) last = n;
            return last;
        }
        let el = links[0].parentElement;
        while (el && el !== box && !links.every(a => el.contains(a))) el = el.parentElement;
        return el && el !== box ? el : links[0].parentElement;
    };
    const restoreAll = el => textNodes(el).forEach(restoreText);

    // ---- covers: our img/video takes the place of Spotify's image (or its
    // music-note placeholder for songs without art), with the same classes and
    // size; Spotify's element is only hidden.
    const overlayCover = (target, cover) => {
        let ov = target.nextElementSibling?.matches('.sao-cover') ? target.nextElementSibling : null;
        if (ov && ov.dataset.cover !== cover) { ov.remove(); ov = null; }
        if (!ov) {
            // Not laid out yet (a row being recycled): try again on the next change.
            const r = target.getBoundingClientRect();
            if (!r.width || !r.height) return;
            ov = document.createElement(isVideo(cover) ? 'video' : 'img');
            ov.className = 'sao-cover ' + (typeof target.className === 'string' ? target.className : '');
            for (const attr of ['style', 'width', 'height']) if (target.hasAttribute(attr)) ov.setAttribute(attr, target.getAttribute(attr));
            ov.style.width = r.width + 'px';
            ov.style.height = r.height + 'px';
            ov.dataset.cover = cover;
            if (isVideo(cover)) {
                Object.assign(ov, { muted: true, playsInline: true, loop: true, preload: 'auto' });
                ov.dataset.saoMade = Date.now();
            }
            ov.src = coverUrl(cover);
            target.after(ov);
        }
        target.classList.add('sao-hidden-cover');
    };
    const removeCover = target => {
        target.classList.remove('sao-hidden-cover');
        if (target.nextElementSibling?.matches('.sao-cover')) target.nextElementSibling.remove();
    };
    const placeholderBox = svg => {
        const r = svg.getBoundingClientRect();
        if (!r.width) return null;
        for (let e = svg.parentElement; e && e !== document.body; e = e.parentElement) {
            if (e.matches('button')) return null;
            const b = e.getBoundingClientRect();
            if (b.width > r.width * 1.5 && b.height > r.height * 1.5) return e;
        }
        return null;
    };
    // A row's cover: its image, or the placeholder Spotify draws for songs without art.
    const rowCover = row => {
        const cell = row.querySelector('[aria-colindex="2"]') || row;
        const img = cell.querySelector('img:not(.sao-cover)');
        if (img) return img;
        const first = cell.firstElementChild;
        return first && !first.matches('.sao-cover') && first.querySelector('svg') && !first.querySelector('[data-encore-id="text"]') ? first : null;
    };

    // ---- applying to track rows.
    const applyRows = () => {
        for (const row of document.querySelectorAll('[data-testid="tracklist-row"]')) {
            const t = I().trackFromRow(row);
            const edit = t && edits[t.uri];
            const marked = row.dataset.saoEdit;
            if (marked && marked !== (edit ? t.uri : '')) {
                restoreAll(row);
                row.querySelectorAll('.sao-hidden-cover').forEach(removeCover);
                delete row.dataset.saoEdit;
            }
            if (!edit) continue;
            row.dataset.saoEdit = t.uri;
            const title = titleNode(row, t.name);
            if (title && edit.title) setText(title, edit.title);
            const line = title && artistLine(title.parentElement);
            if (line && edit.artist) applyArtist(line, edit.artist);
            const target = rowCover(row);
            if (target && edit.cover) overlayCover(target, edit.cover);
        }
    };

    // ---- applying to the now-playing bar and views showing the current song.
    let current = null; // {uri, name, imageIds}
    const applyNowPlaying = () => {
        const edit = current && edits[current.uri];
        const areas = [...document.querySelectorAll('[data-testid="now-playing-bar"], aside, [data-testid="fullscreen-mode-container"], [data-testid="lyrics-cinema"]')];
        for (const area of areas) {
            for (const el of area.querySelectorAll('[data-testid="context-item-info-title"], [data-encore-id="text"], h1, h2, a')) {
                if (!edit?.title) { if (el.dataset.saoText) { restoreAll(el); delete el.dataset.saoText; } continue; }
                const node = titleNode(el, current.name);
                if (node) { setText(node, edit.title); el.dataset.saoText = '1'; }
            }
            for (const sub of area.querySelectorAll('[data-testid="context-item-info-subtitles"]')) {
                if (edit?.artist) { applyArtist(sub, edit.artist); sub.dataset.saoText = '1'; }
                else if (sub.dataset.saoText) { restoreAll(sub); delete sub.dataset.saoText; }
            }
            for (const img of area.querySelectorAll('img:not(.sao-cover)')) {
                const id = SAO.imageId(img.currentSrc || img.src);
                const mine = edit?.cover && (img.dataset.testid === 'cover-art-image' || (id && current.imageIds.has(id)));
                if (mine) overlayCover(img, edit.cover);
                else if (img.classList.contains('sao-hidden-cover')) removeCover(img);
            }
        }
        // Songs without art: Spotify draws a music-note placeholder. Its cover box
        // is the first ancestor clearly bigger than the icon. Used in the player
        // bar, and for big ones (now-playing sidebar, fullscreen) when the current
        // song has no art of its own, so they can only be the current song's.
        const noArt = current && !current.imageIds.size;
        for (const svg of document.querySelectorAll('svg[data-testid="track"]')) {
            if (svg.closest('[data-testid="tracklist-row"], .sao-themes-page')) continue;
            const box = placeholderBox(svg);
            if (!box) continue;
            const inBar = !!box.closest('[data-testid="now-playing-bar"]');
            const big = box.getBoundingClientRect().width >= 100;
            if (edit?.cover && (inBar || (big && noArt))) overlayCover(box, edit.cover);
            else if (box.classList.contains('sao-hidden-cover')) removeCover(box);
        }
        // Hidden placeholders measure 0, so they are only found here: undo them
        // when the edit is gone or its cover changed (the next pass re-adds it).
        for (const box of document.querySelectorAll('.sao-hidden-cover')) {
            if (box.matches('img') || box.closest('[data-testid="tracklist-row"]') || !box.querySelector('svg[data-testid="track"]')) continue;
            const ov = box.nextElementSibling?.matches('.sao-cover') ? box.nextElementSibling : null;
            if (!edit?.cover || !noArt && !box.closest('[data-testid="now-playing-bar"]') || ov?.dataset.cover !== edit.cover) removeCover(box);
        }
        syncVideos();
    };

    // ---- video covers follow the song: same position (looping), paused with it.
    const syncVideos = () => {
        let state;
        try { state = I().player.getState(); } catch { return; }
        const playing = state && !state.isPaused;
        const pos = state ? (state.positionAsOfTimestamp ?? 0) + (playing ? Date.now() - (state.timestamp ?? Date.now()) : 0) : 0;
        for (const v of document.querySelectorAll('video.sao-cover')) {
            const inNowPlaying = !!v.closest('[data-testid="now-playing-bar"], aside, [data-testid="fullscreen-mode-container"]');
            if (!inNowPlaying || !current || !edits[current.uri] || v.dataset.cover !== edits[current.uri].cover) {
                if (!v.paused) v.pause();
                continue;
            }
            // A video made while Spotify is busy can stall with no source and no
            // error; loading it again later fixes it. Up to 3 tries, 1.5 s apart.
            if (v.networkState === HTMLMediaElement.NETWORK_NO_SOURCE && !v.error) {
                const tries = +(v.dataset.saoTries || 0), last = +(v.dataset.saoLast || v.dataset.saoMade || 0);
                if (tries < 3 && Date.now() - last > 1500) {
                    v.dataset.saoTries = tries + 1;
                    v.dataset.saoLast = Date.now();
                    v.load();
                }
            }
            if (!(v.duration > 0)) continue;
            const want = SAO.videoTime(pos, v.duration * 1000);
            if (Math.abs(v.currentTime - want) > 0.35) v.currentTime = want;
            if (playing && v.paused) v.play().catch(() => {});
            if (!playing && !v.paused) v.pause();
        }
    };

    const readCurrent = () => {
        try {
            const item = I().player.getState()?.item;
            current = item ? { uri: item.uri, name: item.name, imageIds: new Set((item.images || []).map(i => SAO.imageId(i.url)).filter(Boolean)) } : null;
        } catch { current = null; }
    };
    const applyAll = () => {
        try { applyRows(); applyNowPlaying(); } catch (e) { console.error('[spotifyao] edits', e); }
    };

    // ---- the edit dialog.
    const editDialog = async t => {
        const old = edits[t.uri] || {};
        const originalArtist = (t.artists || []).map(a => a.name).filter(Boolean).join(', ');
        const title = SAO.ui.el('input', { type: 'text', value: old.title || t.name || '', placeholder: t.name || '' });
        const artist = SAO.ui.el('input', { type: 'text', value: old.artist || originalArtist, placeholder: originalArtist });
        let coverPath = '';
        const coverName = SAO.ui.el('span', {}, old.cover ? (isVideo(old.cover) ? 'Current: video' : 'Current: image') : 'Not changed');
        const error = SAO.ui.el('p', { class: 'sao-error' });
        const pick = SAO.ui.el('button', {
            type: 'button', class: 'sao-btn',
            onclick: async () => {
                error.textContent = '';
                try {
                    const [path] = await SAO.call('pickFiles', 'cover');
                    if (!path) return;
                    if (/\.mp4$/i.test(path)) {
                        const v = await SAO.call('probeVideo', path);
                        if (!SAO.durationOk(v.durationMs, t.durationMs)) { error.textContent = SAO.tooLongMessage(v.durationMs, t.durationMs); return; }
                    }
                    coverPath = path;
                    coverName.textContent = path.split(/[\\/]/).pop();
                } catch (e) { error.textContent = e.message; }
            },
        }, 'Choose image or MP4…');
        const body = SAO.ui.el('div', { class: 'sao-dialog-body' },
            SAO.ui.el('p', {}, 'Only you see these changes, in Spotify on this PC.'),
            SAO.ui.el('label', {}, 'Title', title),
            SAO.ui.el('label', {}, 'Artist', artist),
            SAO.ui.el('label', {}, 'Cover', SAO.ui.el('div', { class: 'sao-cover-row' }, pick, coverName)),
            error);
        for (;;) {
            const ok = await SAO.ui.dialog({ title: 'Edit locally', body, buttons: [{ label: 'Cancel', value: false }, { label: 'Save', value: true, primary: true }] });
            if (!ok) return;
            const box = coverPath ? SAO.ui.progress('Saving') : null;
            box?.set(0.3, /\.mp4$/i.test(coverPath) ? 'Checking the video (converting it if Spotify can\'t play it)…' : 'Saving the cover…');
            try {
                edits[t.uri] = await SAO.call('saveEdit', t.uri, {
                    title: title.value.trim() === (t.name || '') ? '' : title.value.trim(),
                    artist: artist.value.trim() === originalArtist ? '' : artist.value.trim(),
                    coverPath, songMs: t.durationMs, playable: playableCodecs,
                });
                if (!edits[t.uri].title && !edits[t.uri].artist && !edits[t.uri].cover) delete edits[t.uri];
                applyAll();
                return;
            } catch (e) {
                error.textContent = e.message;
            } finally {
                box?.close();
            }
        }
    };

    SAO.edits = {
        playableCodecs,
        // Re-reads edits.json (after changes made outside the dialog) and reapplies.
        reload: async () => { edits = (await SAO.call('getEdits')) || {}; applyAll(); },
        get: uri => edits[uri],
    };

    (async () => {
        await I().ready;
        edits = (await SAO.call('getEdits')) || {};
        I().contextMenu.register({ label: 'Edit locally…', shouldShow: t => !!t.uri, onClick: editDialog });
        I().contextMenu.register({
            label: 'Reset local edits',
            shouldShow: t => !!edits[t.uri],
            onClick: async t => {
                await SAO.call('resetEdit', t.uri);
                delete edits[t.uri];
                applyAll();
            },
        });
        readCurrent();
        try { I().player.events().addListener('update', () => { readCurrent(); applyNowPlaying(); }); } catch {}
        let pending = false;
        new MutationObserver(() => {
            if (pending) return;
            pending = true;
            requestAnimationFrame(() => { pending = false; applyAll(); });
        }).observe(document.body, { childList: true, subtree: true, characterData: true });
        // The player may not be ready yet, and paused songs send no updates: poll.
        setInterval(() => {
            const before = current?.uri;
            readCurrent();
            if (current?.uri !== before) applyNowPlaying();
            else syncVideos();
        }, 500);
        applyAll();
    })().catch(e => console.error('[spotifyao] edits', e));
}
