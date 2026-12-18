// Small dialogs and toasts in Spotify's look.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    const el = (tag, props = {}, ...children) => {
        const e = document.createElement(tag);
        for (const [k, v] of Object.entries(props)) {
            if (k === 'class') e.className = v;
            else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
            else if (v !== undefined && v !== null && v !== false) e.setAttribute(k, v === true ? '' : v);
        }
        for (const c of children.flat()) if (c != null) e.append(c);
        return e;
    };

    // buttons: [{label, value, primary}]; resolves with the clicked value, or null when closed.
    // `body` may be a Node or text; `onOpen(dialog)` can wire up the body.
    const dialog = ({ title, body, buttons = [{ label: 'OK', value: true, primary: true }], onOpen }) =>
        new Promise(resolve => {
            const close = value => {
                overlay.remove();
                document.removeEventListener('keydown', onKey, true);
                resolve(value);
            };
            const onKey = e => {
                if (e.key === 'Escape') {
                    e.stopPropagation();
                    close(null);
                }
            };
            const box = el('div', { class: 'sao-dialog', role: 'dialog', 'aria-label': title },
                el('h2', { class: 'sao-dialog-title' }, title),
                el('div', { class: 'sao-dialog-body' }, typeof body === 'string' ? el('p', {}, body) : body),
                el('div', { class: 'sao-dialog-buttons' },
                    buttons.map(b => el('button', { class: b.primary ? 'sao-btn sao-btn-primary' : 'sao-btn', onclick: () => close(b.value) }, b.label))));
            const overlay = el('div', { class: 'sao-overlay', onmousedown: e => { if (e.target === overlay) close(null); } }, box);
            document.addEventListener('keydown', onKey, true);
            document.body.append(overlay);
            box.dialogClose = close;
            onOpen?.(box);
            box.querySelector('input, select, button.sao-btn-primary')?.focus();
        });

    let toastTimer;
    const toast = text => {
        document.querySelector('.sao-toast')?.remove();
        const t = el('div', { class: 'sao-toast', role: 'status' }, text);
        document.body.append(t);
        clearTimeout(toastTimer);
        toastTimer = setTimeout(() => t.remove(), 5000);
    };

    // A box with a progress bar that can't be dismissed; returns {set(fraction, text), close()}.
    const progress = title => {
        const bar = el('div');
        const label = el('p', {}, '');
        const overlay = el('div', { class: 'sao-overlay' },
            el('div', { class: 'sao-dialog', role: 'dialog', 'aria-label': title },
                el('h2', { class: 'sao-dialog-title' }, title),
                el('div', { class: 'sao-dialog-body' }, label, el('div', { class: 'sao-progress' }, bar))));
        document.body.append(overlay);
        return {
            set(fraction, text) {
                if (typeof fraction === 'number') bar.style.width = Math.round(Math.max(0, Math.min(1, fraction)) * 100) + '%';
                if (text != null) label.textContent = text;
            },
            close: () => overlay.remove(),
        };
    };

    // A small menu under `anchor`; resolves with the chosen value, or null.
    const menu = (anchor, items) => new Promise(resolve => {
        const r = anchor.getBoundingClientRect();
        const done = value => {
            box.remove();
            document.removeEventListener('mousedown', outside, true);
            resolve(value);
        };
        const outside = e => { if (!box.contains(e.target)) done(null); };
        const box = el('ul', { class: 'sao-menu', role: 'menu', style: `top:${r.bottom + 6}px;left:${r.left}px` },
            items.map(i => el('li', {}, el('button', { role: 'menuitem', onclick: () => done(i.value) }, i.label))));
        document.body.append(box);
        setTimeout(() => document.addEventListener('mousedown', outside, true));
    });

    // Public / Local switch; returns {node, value()}.
    const modeSwitch = initial => {
        let mode = initial === 'local' ? 'local' : 'public';
        const buttons = {};
        const pick = m => {
            mode = m;
            for (const [k, b] of Object.entries(buttons)) b.setAttribute('aria-pressed', String(k === m));
        };
        buttons.public = el('button', { type: 'button', onclick: () => pick('public') }, 'Public');
        buttons.local = el('button', { type: 'button', onclick: () => pick('local') }, 'Local');
        const hint = el('p', {});
        const node = el('div', { class: 'sao-mode' }, el('div', { class: 'sao-switch' }, buttons.public, buttons.local), hint);
        const update = () => {
            hint.textContent = mode === 'public'
                ? 'Saved to the playlist: everyone who sees it gets the song (greyed out where the file is missing).'
                : 'Only in Spotify on this PC. Nobody else sees it.';
        };
        for (const b of Object.values(buttons)) b.addEventListener('click', update);
        pick(mode);
        update();
        return { node, value: () => mode };
    };

    SAO.ui = { el, dialog, toast, progress, menu, modeSwitch };
}
