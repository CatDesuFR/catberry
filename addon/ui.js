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

    SAO.ui = { el, dialog, toast };
}
