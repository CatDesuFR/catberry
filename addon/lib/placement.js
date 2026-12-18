// Where local-only songs sit among a playlist's songs.
// A local song remembers the row it follows (`after`, a uid; null = top) and a
// few rows before that (`fallback`), so it keeps its place when songs are
// removed elsewhere, and never disappears.
const SAO = (globalThis.__spotifyaoLib ??= {});

SAO.placeLocal = (rows, locals) => {
    const present = new Set(rows.map(r => r.uid));
    for (const l of locals) present.add('sao:' + l.id);
    const byAnchor = new Map(); // anchor uid (or '' for top) -> locals, in order
    for (const l of locals) {
        const anchor = [l.after, ...(l.fallback || [])].find(u => u != null && u !== 'sao:' + l.id && present.has(u)) ?? '';
        if (!byAnchor.has(anchor)) byAnchor.set(anchor, []);
        byAnchor.get(anchor).push(l);
    }
    const out = [];
    const emitted = new Set();
    const emitAfter = uid => {
        for (const l of byAnchor.get(uid) || []) {
            if (emitted.has(l.id)) continue;
            emitted.add(l.id);
            out.push({ uid: 'sao:' + l.id, uri: l.localUri, local: true, localId: l.id });
            emitAfter('sao:' + l.id);
        }
    };
    emitAfter('');
    for (const r of rows) {
        out.push(r);
        emitAfter(r.uid);
    }
    // Locals anchored only to each other in a loop: put them at the end rather than lose them.
    for (const l of locals)
        if (!emitted.has(l.id)) {
            emitted.add(l.id);
            out.push({ uid: 'sao:' + l.id, uri: l.localUri, local: true, localId: l.id });
        }
    return out;
};

SAO.anchorFor = (rows, index) => {
    const before = rows.slice(0, index).map(r => r.uid).reverse();
    return { after: before[0] ?? null, fallback: before.slice(1, 11) };
};

SAO.playOrder = merged => merged.map(r => r.uri);

const isLocalUid = uid => typeof uid === 'string' && uid.startsWith('sao:');

// Spotify's add/move location, with any local row replaced by the nearest real one.
SAO.realLocation = (merged, location) => {
    const ref = location?.before ?? location?.after;
    if (!ref || typeof ref !== 'object' || !isLocalUid(ref.uid)) return location;
    const i = merged.findIndex(r => r.uid === ref.uid);
    if (location.before) {
        const next = merged.slice(i + 1).find(r => !isLocalUid(r.uid));
        return next ? { before: { uid: next.uid } } : { after: 'end' };
    }
    const prev = merged.slice(0, i).reverse().find(r => !isLocalUid(r.uid));
    return prev ? { after: { uid: prev.uid } } : { before: 'start' };
};

// The anchor for rows dragged to `location` (rows being moved are left out).
SAO.anchorFromLocation = (merged, location, movingUids) => {
    const rest = merged.filter(r => !movingUids.includes(r.uid));
    let index;
    if (location?.before === 'start') index = 0;
    else if (location?.after === 'end') index = rest.length;
    else if (location?.before) index = Math.max(0, rest.findIndex(r => r.uid === location.before.uid));
    else if (location?.after) index = rest.findIndex(r => r.uid === location.after.uid) + 1;
    else index = rest.length;
    if (index < 0) index = rest.length;
    return SAO.anchorFor(rest, index);
};
