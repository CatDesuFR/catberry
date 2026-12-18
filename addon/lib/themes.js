// Theme files start with a comment like BetterDiscord's:
//   /** @name …  @author …  @description …  @version …  @credits …  @devnote … */
// A field runs until the next @field; continuation lines keep their line breaks.
const SAO = (globalThis.__spotifyaoLib ??= {});

SAO.parseThemeMeta = (css, file) => {
    const meta = { name: '', author: '', description: '', version: '', credits: '', devnote: '' };
    const head = /^\s*\/\*([\s\S]*?)\*\//.exec(css || '');
    if (head) {
        const lines = head[1].split('\n').map(l => l.replace(/^\s*\*?\s?/, '').trimEnd());
        let key = null;
        for (const line of lines) {
            const m = /^@(\w+)\s*(.*)$/.exec(line.trim());
            if (m) {
                key = m[1].toLowerCase() in meta ? m[1].toLowerCase() : null;
                if (key) meta[key] = m[2].trim();
            } else if (key && line.trim()) {
                meta[key] += (meta[key] ? '\n' : '') + line.trim();
            }
        }
    }
    if (!meta.name) meta.name = String(file || '').replace(/(\.theme)?\.css$/i, '');
    return meta;
};
