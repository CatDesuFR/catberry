// Talking to the helper: __spotifyao.call(method, ...args) -> Promise.
// The helper acknowledges each call at once (__spotifyao.ack), then answers
// through __spotifyao.reply / __spotifyao.progress. A call nobody acknowledges
// means the helper is gone, and is rejected instead of hanging.
const SAO = (globalThis.__spotifyaoLib ??= {});
{
    let nextId = 0;
    const waiting = new Map();
    const progressFns = new Map();
    const gone = () => new Error("spotifyao's helper isn't running. Reopen Spotify.");
    window.__spotifyao = {
        ackTimeoutMs: 3000,
        call(method, ...args) {
            const id = ++nextId;
            const promise = new Promise((resolve, reject) => {
                const w = { resolve, reject, acked: false };
                waiting.set(id, w);
                try {
                    window.__spotifyaoCall(JSON.stringify({ id, method, args }));
                } catch {
                    waiting.delete(id);
                    reject(gone());
                    return;
                }
                setTimeout(() => {
                    if (waiting.get(id) === w && !w.acked) {
                        waiting.delete(id);
                        progressFns.delete(id);
                        reject(gone());
                    }
                }, window.__spotifyao.ackTimeoutMs);
            });
            promise.id = id;
            return promise;
        },
        ack(id) {
            const w = waiting.get(id);
            if (w) w.acked = true;
        },
        reply(msg) {
            const w = waiting.get(msg.id);
            if (!w) return;
            waiting.delete(msg.id);
            progressFns.delete(msg.id);
            if (msg.ok) w.resolve(msg.result);
            else w.reject(new Error(msg.error));
        },
        progress(id, fraction) {
            try { progressFns.get(id)?.(fraction); } catch {}
        },
        onProgress(id, fn) {
            progressFns.set(id, fn);
        },
    };
    SAO.call = (...a) => window.__spotifyao.call(...a);
    if (SAO_CSS) {
        const addStyle = () => {
            const s = document.createElement('style');
            s.id = 'spotifyao-style';
            s.textContent = SAO_CSS;
            document.head.appendChild(s);
        };
        if (document.head) addStyle();
        else document.addEventListener('DOMContentLoaded', addStyle, { once: true });
    }

    // Ctrl+R reloads Spotify's whole window, like Discord's (spotifyao comes
    // back with it). Spotify ignores the page reloading itself, so the helper
    // reloads it from outside, the way DevTools does.
    if (typeof window.addEventListener === 'function') window.addEventListener('keydown', e => {
        if (!SAO.isReloadKey?.(e)) return;
        e.preventDefault();
        e.stopPropagation();
        if (typeof window.__spotifyaoReload === 'function') window.__spotifyaoReload('');
        else location.reload();
    }, true);
}
