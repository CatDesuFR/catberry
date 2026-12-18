// The theme loader: "Themes" above "Log out" in the profile menu opens a page
// listing the .css files in spotifyao's themes folder, each with an on/off
// switch, plus QuickCSS. Enabled themes are applied as <style> tags.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    const ui = () => SAO.ui;
    let themes = []; // [{file, css, enabled, meta}]

    // ---- applying: one <style> per enabled theme, QuickCSS last.
    const whenHead = () => new Promise(resolve => {
        if (document.head) return resolve();
        new MutationObserver((_, o) => { if (document.head) { o.disconnect(); resolve(); } })
            .observe(document, { childList: true, subtree: true });
    });
    const styleFor = key => {
        let s = document.querySelector(`style[data-sao-theme="${CSS.escape(key)}"]`);
        if (!s) {
            s = document.createElement('style');
            s.dataset.saoTheme = key;
            document.head.append(s);
        }
        return s;
    };
    const apply = async () => {
        const [list, quick] = await Promise.all([SAO.call('listThemes'), SAO.call('getQuickCss')]);
        themes = list.map(t => ({ ...t, meta: SAO.parseThemeMeta(t.css, t.file) }));
        await whenHead();
        const wanted = new Set();
        for (const t of themes.filter(t => t.enabled)) {
            wanted.add('file:' + t.file);
            const s = styleFor('file:' + t.file);
            if (s.textContent !== t.css) s.textContent = t.css;
        }
        wanted.add('quick');
        const q = styleFor('quick');
        if (q.textContent !== quick) q.textContent = quick;
        document.head.append(q); // QuickCSS wins over themes
        for (const s of document.querySelectorAll('style[data-sao-theme]'))
            if (!wanted.has(s.dataset.saoTheme)) s.remove();
    };

    // ---- icons (16px, currentColor).
    const icon = d => {
        const ns = 'http://www.w3.org/2000/svg';
        const svg = document.createElementNS(ns, 'svg');
        for (const [k, v] of Object.entries({ viewBox: '0 0 16 16', width: 16, height: 16, fill: 'currentColor', 'aria-hidden': 'true' }))
            svg.setAttribute(k, v);
        const p = document.createElementNS(ns, 'path');
        p.setAttribute('d', d);
        svg.append(p);
        return svg;
    };
    const ICONS = {
        folder: 'M1 3.5A1.5 1.5 0 0 1 2.5 2h3.88a1.5 1.5 0 0 1 1.06.44L8.56 3.5h4.94A1.5 1.5 0 0 1 15 5v7.5a1.5 1.5 0 0 1-1.5 1.5h-11A1.5 1.5 0 0 1 1 12.5z',
        reload: 'M8 2.5a5.5 5.5 0 1 0 5.39 6.6.75.75 0 0 1 1.47.3A7 7 0 1 1 12.95 3.05V1.75a.75.75 0 0 1 1.5 0v3.5a.75.75 0 0 1-.75.75h-3.5a.75.75 0 0 1 0-1.5h1.65A5.48 5.48 0 0 0 8 2.5',
        brush: 'M14.7 1.3a1 1 0 0 1 0 1.4L9.4 8l-1.4-1.4 5.3-5.3a1 1 0 0 1 1.4 0M7.3 7.3l1.4 1.4-.6.6A3.5 3.5 0 0 1 5 13.5c-1.2.9-2.6 1.2-4 1 .7-.8 1-1.9 1-3a3 3 0 0 1 3.1-3z',
        close: 'M2.47 2.47a.75.75 0 0 1 1.06 0L8 6.94l4.47-4.47a.75.75 0 1 1 1.06 1.06L9.06 8l4.47 4.47a.75.75 0 1 1-1.06 1.06L8 9.06l-4.47 4.47a.75.75 0 0 1-1.06-1.06L6.94 8 2.47 3.53a.75.75 0 0 1 0-1.06',
    };

    // ---- the page.
    const textDialog = (title, text) => ui().dialog({ title, body: ui().el('p', { class: 'sao-pre' }, text) });
    const quickCssDialog = async () => {
        const area = ui().el('textarea', { class: 'sao-code', spellcheck: 'false', rows: 18 });
        area.value = await SAO.call('getQuickCss');
        const ok = await ui().dialog({
            title: 'QuickCSS',
            body: ui().el('div', { class: 'sao-dialog-body' }, ui().el('p', {}, 'CSS here applies on top of your themes, right away.'), area),
            buttons: [{ label: 'Cancel', value: false }, { label: 'Save', value: true, primary: true }],
            onOpen: () => area.focus(),
        });
        if (!ok) return;
        await SAO.call('setQuickCss', area.value);
        await apply();
    };

    const card = t => {
        const sw = ui().el('button', {
            class: 'sao-toggle', role: 'switch', 'aria-checked': String(!!t.enabled), 'aria-label': 'Turn on ' + t.meta.name,
            onclick: async () => {
                sw.disabled = true;
                try {
                    await SAO.call('setThemeEnabled', t.file, !t.enabled);
                    await apply();
                    render();
                } catch (e) {
                    ui().toast(e.message);
                    sw.disabled = false;
                }
            },
        });
        const links = [];
        if (t.meta.credits) links.push(ui().el('button', { class: 'sao-link', onclick: () => textDialog('Credits: ' + t.meta.name, t.meta.credits) }, 'Credits'));
        if (t.meta.devnote) links.push(ui().el('button', { class: 'sao-link', onclick: () => textDialog('Dev Note: ' + t.meta.name, t.meta.devnote) }, 'Dev Note'));
        const foot = links.length ? ui().el('div', { class: 'sao-theme-links' }, links.flatMap((l, i) => i ? [ui().el('span', {}, ' • '), l] : [l])) : null;
        return ui().el('div', { class: 'sao-theme-card' + (t.enabled ? ' sao-on' : '') },
            ui().el('div', { class: 'sao-theme-head' },
                ui().el('div', {},
                    ui().el('div', { class: 'sao-theme-name' }, t.meta.name + (t.meta.version ? ' ' : ''), t.meta.version ? ui().el('span', { class: 'sao-theme-version' }, 'v' + t.meta.version) : null),
                    t.meta.author ? ui().el('div', { class: 'sao-theme-author' }, 'by ' + t.meta.author) : null),
                sw),
            t.meta.description ? ui().el('p', { class: 'sao-theme-desc' }, t.meta.description) : null,
            foot);
    };

    const info = (title, ...body) => ui().el('div', { class: 'sao-info' }, ui().el('h3', {}, title), ...body);
    let page = null;
    const render = () => {
        if (!page) return;
        const content = page.querySelector('.sao-themes-content');
        content.replaceChildren(
            ui().el('div', { class: 'sao-tabs' }, ui().el('span', { class: 'sao-tab sao-tab-on' }, 'Local Themes')),
            info('Theme Performance', ui().el('p', {},
                'Themes and QuickCSS can slow Spotify down. If it feels laggy, turn your themes off to see whether they are the cause. The usual culprit is the ',
                ui().el('code', {}, ':has()'), ' selector.')),
            info('Adding Themes', ui().el('p', {},
                'A theme is a .css file. Put it in your themes folder (Open Themes Folder), then press Load missing Themes.')),
            info('Theme Header', ui().el('p', {},
                'Start a theme with a comment to name it: ', ui().el('code', {}, '/** @name … @author … @description … @version … @credits … @devnote … */'),
                '. Credits and Dev Note show up as buttons on its card.')),
            ui().el('h2', { class: 'sao-section' }, 'Local Themes'),
            ui().el('div', { class: 'sao-actions' },
                ui().el('button', { class: 'sao-action', onclick: () => SAO.call('openThemesFolder').catch(e => ui().toast(e.message)) }, icon(ICONS.folder), 'Open Themes Folder'),
                ui().el('button', { class: 'sao-action', onclick: async () => { await apply(); render(); ui().toast(`${themes.length} theme${themes.length === 1 ? '' : 's'} found.`); } }, icon(ICONS.reload), 'Load missing Themes'),
                ui().el('button', { class: 'sao-action', onclick: () => quickCssDialog().catch(e => ui().toast(e.message)) }, icon(ICONS.brush), 'Edit QuickCSS')),
            themes.length
                ? ui().el('div', { class: 'sao-theme-grid' }, themes.map(card))
                : ui().el('p', { class: 'sao-empty' }, 'No themes yet. Put a .css file in your themes folder, then press Load missing Themes.'));
    };

    const closePage = () => {
        page?.remove();
        page = null;
        document.removeEventListener('keydown', onKey, true);
    };
    const onKey = e => { if (e.key === 'Escape' && !document.querySelector('.sao-overlay')) { e.stopPropagation(); closePage(); } };
    const openPage = async () => {
        const host = document.querySelector('.main-view-container');
        if (!host) return;
        closePage();
        page = ui().el('div', { class: 'sao-themes-page', role: 'region', 'aria-label': 'Themes' },
            ui().el('div', { class: 'sao-themes-top' },
                ui().el('h1', {}, 'Themes'),
                ui().el('button', { class: 'sao-close', 'aria-label': 'Close', onclick: closePage }, icon(ICONS.close))),
            ui().el('div', { class: 'sao-themes-content' }));
        if (getComputedStyle(host).position === 'static') host.style.position = 'relative';
        host.append(page);
        document.addEventListener('keydown', onKey, true);
        render();
        try { await apply(); render(); } catch (e) { ui().toast(e.message); }
    };

    // ---- "Themes" above "Log out".
    const addMenuItem = () => {
        const logout = document.querySelector('[data-testid="user-widget-dropdown-logout"]');
        const li = logout?.closest('li');
        if (!li || li.parentElement.querySelector('.sao-themes-item')) return;
        const item = li.cloneNode(true);
        item.classList.add('sao-themes-item');
        const button = item.querySelector('button');
        button.removeAttribute('data-testid');
        const label = button.querySelector('span') || button;
        label.textContent = 'Themes';
        button.addEventListener('click', e => {
            e.preventDefault();
            e.stopPropagation();
            document.querySelector('[data-testid="user-widget-link"]')?.click(); // closes the menu
            openPage();
        });
        li.before(item);
    };

    apply().catch(e => console.error('[spotifyao] themes', e));
    (async () => {
        await SAO.internals.ready;
        SAO.internals.nav.onChange(closePage);
        let pending = false;
        new MutationObserver(() => {
            if (pending) return;
            pending = true;
            requestAnimationFrame(() => { pending = false; addMenuItem(); });
        }).observe(document.body, { childList: true, subtree: true });
    })().catch(e => console.error('[spotifyao] themes', e));

    SAO.themes = { apply, open: openPage, close: closePage };
}
