// The Import button (between Add and Mix): songs from files or a SoundCloud link,
// added to the playlist as Public or Local.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    const I = () => SAO.internals;
    const isWindows = navigator.userAgent.includes('Windows');
    const TEXT = {
        set: "That's a SoundCloud playlist. Paste a link to a single track.",
        notTrack: "That doesn't look like a SoundCloud track link.",
        invalid: "That doesn't look like a SoundCloud track link.",
        notIndexed: "Spotify didn't pick up the file. Check that Local Files is on in Spotify's settings.",
    };

    const askMode = async (title, extraBody) => {
        const saved = await SAO.call('getSetting', 'importMode').catch(() => null);
        const sw = SAO.ui.modeSwitch(saved || 'public');
        const ok = await SAO.ui.dialog({
            title,
            body: SAO.ui.el('div', { class: 'sao-dialog-body' }, extraBody ?? null, sw.node),
            buttons: [{ label: 'Cancel', value: false }, { label: 'Add', value: true, primary: true }],
        });
        if (!ok) return null;
        await SAO.call('setSetting', 'importMode', sw.value()).catch(() => {});
        return sw.value();
    };

    // Waits for Spotify to list each file, then adds them as Public or Local.
    const addToPlaylist = async (playlistUri, infos, mode, box) => {
        const { music: musicFolder } = await SAO.call('getPaths');
        const uris = [];
        for (const [i, info] of infos.entries()) {
            box.set(null, `Waiting for Spotify to find ${info.title || info.fileName} (${i + 1}/${infos.length})…`);
            const uri = await I().localFiles.localUriFor(info, 30000, musicFolder);
            if (!uri) throw new Error(TEXT.notIndexed);
            uris.push(uri);
        }
        if (mode === 'local') await SAO.local.addLocalSongs(playlistUri, uris.map(localUri => ({ localUri })));
        else await I().apis.PlaylistAPI.add(playlistUri, uris, { after: 'end' });
    };

    const fromFiles = async playlistUri => {
        const paths = await SAO.call('pickFiles', 'audio');
        if (!paths?.length) return;
        const mode = await askMode(paths.length === 1 ? 'Import 1 song' : `Import ${paths.length} songs`);
        if (!mode) return;
        const box = SAO.ui.progress('Importing');
        try {
            const call = SAO.call('importFiles', paths);
            window.__spotifyao.onProgress(call.id, f => box.set(f * 0.5, 'Copying into your spotifyao music folder…'));
            const infos = await call;
            box.set(0.5);
            await addToPlaylist(playlistUri, infos, mode, box);
            SAO.ui.toast(infos.length === 1 ? 'Imported 1 song.' : `Imported ${infos.length} songs.`);
        } finally {
            box.close();
        }
    };

    const ensureTools = async () => {
        const missing = await SAO.call('toolsMissing');
        if (!missing.length) return true;
        if (!isWindows) throw new Error(`SoundCloud needs ${missing.join(' and ')}. Install them with your package manager.`);
        const ok = await SAO.ui.dialog({
            title: 'Download tools?',
            body: 'SoundCloud needs yt-dlp and ffmpeg (about 100 MB). Download them now?',
            buttons: [{ label: 'Not now', value: false }, { label: 'Download', value: true, primary: true }],
        });
        if (!ok) return false;
        const box = SAO.ui.progress('Downloading yt-dlp and ffmpeg');
        box.set(0.1, 'This can take a minute…');
        try { await SAO.call('installTools'); } finally { box.close(); }
        return true;
    };

    const fromSoundCloud = async playlistUri => {
        if (!(await ensureTools())) return;
        let error = '', text = '';
        for (;;) {
            const input = SAO.ui.el('input', { type: 'text', placeholder: 'https://soundcloud.com/artist/track', value: text });
            const extra = SAO.ui.el('div', { class: 'sao-dialog-body' },
                SAO.ui.el('label', {}, 'SoundCloud link', input),
                error ? SAO.ui.el('p', { class: 'sao-error' }, error) : null);
            const mode = await askMode('Add from SoundCloud', extra);
            if (!mode) return;
            text = input.value;
            const parsed = SAO.parseSoundCloudUrl(text);
            if (parsed.error) { error = TEXT[parsed.error]; continue; }
            const box = SAO.ui.progress('Adding from SoundCloud');
            try {
                const call = SAO.call('downloadSoundCloud', parsed.url);
                box.set(0, 'Downloading…');
                window.__spotifyao.onProgress(call.id, f => box.set(f * 0.8, 'Downloading…'));
                let info;
                try { info = await call; } catch (e) { throw new Error("Couldn't download that track: " + e.message); }
                box.set(0.85);
                await addToPlaylist(playlistUri, [info], mode, box);
                SAO.ui.toast(`Added ${info.title || 'the track'}.`);
            } finally {
                box.close();
            }
            return;
        }
    };

    const importIcon = () => {
        const ns = 'http://www.w3.org/2000/svg';
        const svg = document.createElementNS(ns, 'svg');
        svg.setAttribute('viewBox', '0 0 16 16');
        svg.setAttribute('aria-hidden', 'true');
        svg.setAttribute('width', '16');
        svg.setAttribute('height', '16');
        svg.setAttribute('fill', 'currentColor');
        const p = document.createElementNS(ns, 'path');
        p.setAttribute('d', 'M8 1a.75.75 0 0 1 .75.75v7.69l2.72-2.72a.75.75 0 1 1 1.06 1.06l-4 4a.75.75 0 0 1-1.06 0l-4-4a.75.75 0 0 1 1.06-1.06l2.72 2.72V1.75A.75.75 0 0 1 8 1M2 13.25a.75.75 0 0 1 .75-.75h10.5a.75.75 0 0 1 0 1.5H2.75a.75.75 0 0 1-.75-.75');
        svg.append(p);
        return svg;
    };

    const placeButton = () => {
        const add = document.querySelector('button[data-restore-focus-key="assisted_curation"]');
        if (!add || document.querySelector('#sao-import')) return;
        // Add's own slot: the child, holding Add, of the element Add and Mix share.
        const mix = document.querySelector('button[aria-label="Mix"]');
        let wrapper = add;
        if (mix) while (wrapper.parentElement && !wrapper.parentElement.contains(mix)) wrapper = wrapper.parentElement;
        if (wrapper.querySelectorAll('button').length > 1) wrapper = add;
        const copy = wrapper.cloneNode(true);
        copy.id = 'sao-import';
        const button = copy.tagName === 'BUTTON' ? copy : copy.querySelector('button');
        button.removeAttribute('data-restore-focus-key');
        button.removeAttribute('aria-pressed');
        button.setAttribute('aria-label', 'Import');
        const oldIcon = button.querySelector('svg');
        oldIcon?.replaceWith(importIcon());
        const walker = document.createTreeWalker(button, NodeFilter.SHOW_TEXT);
        let textNode = null;
        while (walker.nextNode()) if (walker.currentNode.textContent.trim()) textNode = walker.currentNode;
        if (textNode) textNode.textContent = 'Import';
        else button.append('Import');
        button.addEventListener('click', async e => {
            e.preventDefault();
            e.stopPropagation();
            const playlistUri = I().nav.currentPlaylistUri();
            if (!playlistUri) return;
            const choice = await SAO.ui.menu(button, [
                { label: 'From files…', value: 'files' },
                { label: 'From SoundCloud link…', value: 'soundcloud' },
            ]);
            try {
                if (choice === 'files') await fromFiles(playlistUri);
                else if (choice === 'soundcloud') await fromSoundCloud(playlistUri);
            } catch (err) {
                SAO.ui.dialog({ title: "Couldn't add that", body: err.message });
            }
        });
        wrapper.after(copy);
    };

    (async () => {
        await I().ready;
        if (!I().has.playlist || !I().has.localFiles) return;
        let pending = false;
        new MutationObserver(() => {
            if (pending) return;
            pending = true;
            requestAnimationFrame(() => { pending = false; placeButton(); });
        }).observe(document.body, { childList: true, subtree: true });
        placeButton();
    })().catch(e => console.error('[spotifyao] import', e));
}
